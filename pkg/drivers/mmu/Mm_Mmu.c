/**
 * @file    Mm_Mmu.c
 * @brief   MMU 实现：静态页表池 + 三级映射 + 块拆分/失效/TLB 维护。
 */

#include "Mm_Mmu.h"
#include <string.h>

#define MM_MAX_TABLES       ((size_t)32U)
#define MM_ENTRIES          ((size_t)512U)
#define MM_TABLE_BYTES      ((size_t)4096U)
#define MM_L0_INDEX(va)     ((size_t)(((va) >> 30U) & 0x1FFU))
#define MM_L1_INDEX(va)     ((size_t)(((va) >> 21U) & 0x1FFU))
#define MM_L2_INDEX(va)     ((size_t)(((va) >> 12U) & 0x1FFU))

static Mm_MmuEntryType *Mm_MmuPool;
static size_t Mm_MmuPoolTables;
static size_t Mm_MmuNextTable;
static Mm_MmuEntryType *Mm_MmuRoot;
static int Mm_MmuEnabledFlag;

static Mm_MmuEntryType *Mm_MmuAllocTable(void)
{
    Mm_MmuEntryType *table;

    if (Mm_MmuNextTable >= Mm_MmuPoolTables) {
        return NULL;
    }

    table = &Mm_MmuPool[Mm_MmuNextTable * MM_ENTRIES];
    ++Mm_MmuNextTable;
    memset(table, 0, MM_TABLE_BYTES);

    return table;
}

static Mm_MmuEntryType *Mm_MmuNextTableOf(Mm_MmuEntryType entry)
{
    return (Mm_MmuEntryType *)(uintptr_t)(entry & MM_ADDR_MASK);
}

static Mm_MmuEntryType Mm_MmuEntryAttr(Mm_MmuEntryType entry)
{
    return entry & ~(MM_ADDR_MASK | (Mm_MmuEntryType)0x3ULL);
}

static void Mm_MmuTlbInvalidate(void)
{
#if defined(__aarch64__)
    __asm__ volatile("dsb ishst\n\t"
                     "tlbi vmalle1\n\t"
                     "dsb ish\n\t"
                     "isb" ::: "memory");
#endif
}

static void Mm_MmuFlushBarrier(void)
{
#if defined(__aarch64__)
    __asm__ volatile("dsb ish" ::: "memory");
#endif
}

/* Ensure a level2 table under a root entry. Splits a 1GB block if needed. */
static Mm_MmuEntryType *Mm_MmuEnsureL1Table(Mm_MmuEntryType *entry)
{
    Mm_MmuEntryType *next;
    uint64_t base;
    Mm_MmuEntryType attr;
    size_t i;

    if ((*entry & MM_DESC_VALID) == 0ULL) {
        next = Mm_MmuAllocTable();
        if (next == NULL) {
            return NULL;
        }
        *entry = ((Mm_MmuEntryType)(uintptr_t)next & MM_ADDR_MASK) |
                 MM_DESC_TABLE;
        return next;
    }
    if ((*entry & 0x3ULL) == MM_DESC_TABLE) {
        return Mm_MmuNextTableOf(*entry);
    }
    if ((*entry & 0x3ULL) != MM_DESC_BLOCK) {
        return NULL;
    }

    next = Mm_MmuAllocTable();
    if (next == NULL) {
        return NULL;
    }
    base = *entry & MM_ADDR_MASK;
    attr = Mm_MmuEntryAttr(*entry);
    for (i = 0U; i < MM_ENTRIES; ++i) {
        uint64_t pa = base + ((uint64_t)i * MM_BLOCK_SIZE_2M);

        next[i] = (pa & MM_ADDR_MASK) | attr | MM_DESC_BLOCK;
    }
    *entry = ((Mm_MmuEntryType)(uintptr_t)next & MM_ADDR_MASK) |
             MM_DESC_TABLE;
    return next;
}

/* Ensure a level3 page table under a level2 entry. Splits a 2MB block. */
static Mm_MmuEntryType *Mm_MmuEnsureL2Table(Mm_MmuEntryType *entry)
{
    Mm_MmuEntryType *next;
    uint64_t base;
    Mm_MmuEntryType attr;
    size_t i;

    if ((*entry & MM_DESC_VALID) == 0ULL) {
        next = Mm_MmuAllocTable();
        if (next == NULL) {
            return NULL;
        }
        *entry = ((Mm_MmuEntryType)(uintptr_t)next & MM_ADDR_MASK) |
                 MM_DESC_TABLE;
        return next;
    }
    if ((*entry & 0x3ULL) == MM_DESC_TABLE) {
        return Mm_MmuNextTableOf(*entry);
    }
    if ((*entry & 0x3ULL) != MM_DESC_BLOCK) {
        return NULL;
    }

    next = Mm_MmuAllocTable();
    if (next == NULL) {
        return NULL;
    }
    base = *entry & MM_ADDR_MASK;
    attr = Mm_MmuEntryAttr(*entry);
    for (i = 0U; i < MM_ENTRIES; ++i) {
        uint64_t pa = base + ((uint64_t)i * MM_PAGE_SIZE);

        next[i] = (pa & MM_ADDR_MASK) | attr | MM_DESC_PAGE;
    }
    *entry = ((Mm_MmuEntryType)(uintptr_t)next & MM_ADDR_MASK) |
             MM_DESC_TABLE;
    return next;
}

static int32_t Mm_MmuMapPage(Mm_MmuEntryType *root, uint64_t virt,
                             uint64_t phys, uint64_t attributes)
{
    Mm_MmuEntryType *l2;
    Mm_MmuEntryType *l3;

    l2 = Mm_MmuEnsureL1Table(&root[MM_L0_INDEX(virt)]);
    if (l2 == NULL) {
        return -1;
    }
    l3 = Mm_MmuEnsureL2Table(&l2[MM_L1_INDEX(virt)]);
    if (l3 == NULL) {
        return -2;
    }

    l3[MM_L2_INDEX(virt)] = (phys & MM_ADDR_MASK) |
                            (attributes & ~(Mm_MmuEntryType)0x3ULL) |
                            MM_DESC_PAGE;
    return 0;
}

int32_t Mm_MmuInit(void *pool, size_t poolBytes)
{
    if ((pool == NULL) || ((poolBytes % MM_TABLE_BYTES) != 0U) ||
        (((uintptr_t)pool & (uintptr_t)(MM_TABLE_BYTES - 1U)) != 0U)) {
        return -1;
    }

    Mm_MmuPool = (Mm_MmuEntryType *)pool;
    Mm_MmuPoolTables = poolBytes / MM_TABLE_BYTES;
    Mm_MmuNextTable = 0U;
    Mm_MmuEnabledFlag = 0;
    Mm_MmuRoot = Mm_MmuAllocTable();
    if (Mm_MmuRoot == NULL) {
        return -2;
    }
    return 0;
}

int32_t Mm_MmuMap(uint64_t virt, uint64_t phys, uint64_t size,
                  uint64_t attributes)
{
    uint64_t remaining = size;

    if ((Mm_MmuRoot == NULL) || (size == 0ULL)) {
        return -1;
    }
    if (((virt | phys | size) & (MM_PAGE_SIZE - 1ULL)) != 0ULL) {
        return -2;
    }

    while (remaining > 0ULL) {
        Mm_MmuEntryType *l1_entry = &Mm_MmuRoot[MM_L0_INDEX(virt)];
        Mm_MmuEntryType *l2_entry;
        int32_t ret;

        if ((remaining >= MM_BLOCK_SIZE_1G) &&
            ((virt & (MM_BLOCK_SIZE_1G - 1ULL)) == 0ULL) &&
            ((phys & (MM_BLOCK_SIZE_1G - 1ULL)) == 0ULL) &&
            ((*l1_entry & 0x3ULL) != MM_DESC_TABLE)) {
            *l1_entry = (phys & MM_ADDR_MASK) |
                        (attributes & ~(Mm_MmuEntryType)0x3ULL) |
                        MM_DESC_BLOCK;
            virt += MM_BLOCK_SIZE_1G;
            phys += MM_BLOCK_SIZE_1G;
            remaining -= MM_BLOCK_SIZE_1G;
            continue;
        }
        if ((remaining >= MM_BLOCK_SIZE_2M) &&
            ((virt & (MM_BLOCK_SIZE_2M - 1ULL)) == 0ULL) &&
            ((phys & (MM_BLOCK_SIZE_2M - 1ULL)) == 0ULL)) {
            l2_entry = Mm_MmuEnsureL1Table(l1_entry);
            if (l2_entry == NULL) {
                return -1;
            }
            if ((l2_entry[MM_L1_INDEX(virt)] & 0x3ULL) != MM_DESC_TABLE) {
                l2_entry[MM_L1_INDEX(virt)] =
                    (phys & MM_ADDR_MASK) |
                    (attributes & ~(Mm_MmuEntryType)0x3ULL) |
                    MM_DESC_BLOCK;
                virt += MM_BLOCK_SIZE_2M;
                phys += MM_BLOCK_SIZE_2M;
                remaining -= MM_BLOCK_SIZE_2M;
                continue;
            }
        }
        ret = Mm_MmuMapPage(Mm_MmuRoot, virt, phys, attributes);
        if (ret != 0) {
            return ret;
        }
        virt += MM_PAGE_SIZE;
        phys += MM_PAGE_SIZE;
        remaining -= MM_PAGE_SIZE;
    }
    Mm_MmuFlushBarrier();
    return 0;
}

typedef struct Mm_MmuWalkResult_tag {
    Mm_MmuEntryType *p_entry;
    uint64_t         map_size;
    uint64_t         virt_base;
} Mm_MmuWalkResult;

/* Find a leaf (block or page). If split_to_pages is true, blocks are
 * converted down to 4KB page tables before returning. */
static int32_t Mm_MmuWalk(uint64_t virt, int32_t split_to_pages,
                          Mm_MmuWalkResult *p_out)
{
    Mm_MmuEntryType *entry;
    Mm_MmuEntryType *l2;
    Mm_MmuEntryType *l3;

    if (Mm_MmuRoot == NULL) {
        return -1;
    }
    entry = &Mm_MmuRoot[MM_L0_INDEX(virt)];
    if ((*entry & MM_DESC_VALID) == 0ULL) {
        return -2;
    }
    if ((*entry & 0x3ULL) == MM_DESC_BLOCK) {
        if (split_to_pages != 0) {
            l2 = Mm_MmuEnsureL1Table(entry);
            if (l2 == NULL) {
                return -3;
            }
        } else {
            p_out->p_entry = entry;
            p_out->map_size = MM_BLOCK_SIZE_1G;
            p_out->virt_base =
                virt & ~(MM_BLOCK_SIZE_1G - 1ULL);
            return 0;
        }
    }
    if ((*entry & 0x3ULL) != MM_DESC_TABLE) {
        return -4;
    }
    l2 = Mm_MmuNextTableOf(*entry);
    entry = &l2[MM_L1_INDEX(virt)];
    if ((*entry & MM_DESC_VALID) == 0ULL) {
        return -5;
    }
    if ((*entry & 0x3ULL) == MM_DESC_BLOCK) {
        if (split_to_pages != 0) {
            l3 = Mm_MmuEnsureL2Table(entry);
            if (l3 == NULL) {
                return -6;
            }
        } else {
            p_out->p_entry = entry;
            p_out->map_size = MM_BLOCK_SIZE_2M;
            p_out->virt_base = virt & ~(MM_BLOCK_SIZE_2M - 1ULL);
            return 0;
        }
    }
    if ((*entry & 0x3ULL) != MM_DESC_TABLE) {
        return -7;
    }
    l3 = Mm_MmuNextTableOf(*entry);
    entry = &l3[MM_L2_INDEX(virt)];
    if ((*entry & MM_DESC_VALID) == 0ULL) {
        return -8;
    }
    if ((*entry & 0x3ULL) != MM_DESC_PAGE) {
        return -9;
    }
    p_out->p_entry = entry;
    p_out->map_size = MM_PAGE_SIZE;
    p_out->virt_base = virt & ~(MM_PAGE_SIZE - 1ULL);
    return 0;
}

int32_t Mm_MmuUpdateMap(uint64_t virt, uint64_t size, uint64_t attributes)
{
    uint64_t offset;

    if ((Mm_MmuRoot == NULL) || (size == 0ULL) ||
        (((virt | size) & (MM_PAGE_SIZE - 1ULL)) != 0ULL)) {
        return -1;
    }

    for (offset = 0ULL; offset < size; ) {
        Mm_MmuWalkResult walk;
        uint64_t cur = virt + offset;
        int32_t ret;
        int32_t need_split = 1;

        ret = Mm_MmuWalk(cur, 0, &walk);
        if (ret != 0) {
            return -2;
        }
        if ((walk.map_size > MM_PAGE_SIZE) &&
            (((cur & (walk.map_size - 1ULL)) == 0ULL)) &&
            ((size - offset) >= walk.map_size)) {
            need_split = 0;
        }
        if ((walk.map_size > MM_PAGE_SIZE) && (need_split != 0)) {
            ret = Mm_MmuWalk(cur, 1, &walk);
            if (ret != 0) {
                return -3;
            }
        }
        if (walk.map_size > MM_PAGE_SIZE) {
            *walk.p_entry = (*walk.p_entry & MM_ADDR_MASK) |
                            MM_DESC_BLOCK |
                            (attributes & ~(Mm_MmuEntryType)0x3ULL);
            offset += walk.map_size;
        } else {
            *walk.p_entry = (*walk.p_entry & MM_ADDR_MASK) |
                            MM_DESC_PAGE |
                            (attributes & ~(Mm_MmuEntryType)0x3ULL);
            offset += MM_PAGE_SIZE;
        }
    }
    Mm_MmuTlbInvalidate();
    return 0;
}

int32_t Mm_MmuUnmap(uint64_t virt, uint64_t size)
{
    uint64_t offset;

    if ((Mm_MmuRoot == NULL) || (size == 0ULL) ||
        (((virt | size) & (MM_PAGE_SIZE - 1ULL)) != 0ULL)) {
        return -1;
    }

    for (offset = 0ULL; offset < size; ) {
        Mm_MmuWalkResult walk;
        uint64_t cur = virt + offset;
        int32_t ret;

        ret = Mm_MmuWalk(cur, 0, &walk);
        if (ret != 0) {
            offset += MM_PAGE_SIZE;
            continue;
        }
        if ((walk.map_size > MM_PAGE_SIZE) &&
            (((cur & (walk.map_size - 1ULL)) == 0ULL)) &&
            ((size - offset) >= walk.map_size)) {
            *walk.p_entry = 0ULL;
            offset += walk.map_size;
            continue;
        }
        if (walk.map_size > MM_PAGE_SIZE) {
            ret = Mm_MmuWalk(cur, 1, &walk);
            if (ret != 0) {
                offset += MM_PAGE_SIZE;
                continue;
            }
        }
        *walk.p_entry = 0ULL;
        offset += MM_PAGE_SIZE;
    }
    Mm_MmuTlbInvalidate();
    return 0;
}

int32_t Mm_MmuQuery(uint64_t virt, uint64_t *pPhys, uint64_t *pAttr,
                    uint64_t *pSize)
{
    Mm_MmuWalkResult walk;
    int32_t ret = Mm_MmuWalk(virt, 0, &walk);
    uint64_t pa_base;
    uint64_t attr;

    if (ret != 0) {
        return -1;
    }
    pa_base = *walk.p_entry & MM_ADDR_MASK;
    attr = Mm_MmuEntryAttr(*walk.p_entry);
    if (pPhys != NULL) {
        *pPhys = pa_base | (virt & (walk.map_size - 1ULL));
    }
    if (pAttr != NULL) {
        *pAttr = attr;
    }
    if (pSize != NULL) {
        *pSize = walk.map_size;
    }
    return 0;
}

uint64_t *Mm_MmuGetBase(void)
{
    return (uint64_t *)Mm_MmuRoot;
}

void Mm_MmuEnable(void)
{
#if defined(__aarch64__)
    uint64_t mair = (0x00ULL) | (0xFFULL << 8) | (0xAAULL << 16) |
                    (0x44ULL << 24);
    uint64_t tcr = (16ULL << 0) | (16ULL << 16) | (1ULL << 8) |
                   (1ULL << 10) | (3ULL << 12) | (0ULL << 14) |
                   (1ULL << 23) | (1ULL << 31);
    uint64_t sctlr;
    uint64_t ttbr = (uint64_t)(uintptr_t)Mm_MmuRoot;

    if (Mm_MmuRoot == NULL) {
        return;
    }
    __asm__ volatile("msr mair_el1, %0" : : "r"(mair));
    __asm__ volatile("msr tcr_el1, %0" : : "r"(tcr));
    __asm__ volatile("msr ttbr0_el1, %0" : : "r"(ttbr));
    __asm__ volatile("isb");
    __asm__ volatile("dsb sy");
    __asm__ volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
    sctlr |= (1ULL << 0);
    sctlr &= ~(1ULL << 1);
    __asm__ volatile("msr sctlr_el1, %0" : : "r"(sctlr));
    __asm__ volatile("isb");
#endif
    Mm_MmuEnabledFlag = 1;
}

void Mm_MmuDisable(void)
{
#if defined(__aarch64__)
    uint64_t sctlr;

    __asm__ volatile("mrs %0, sctlr_el1" : "=r"(sctlr));
    sctlr &= ~(1ULL << 0);
    __asm__ volatile("msr sctlr_el1, %0" : : "r"(sctlr));
    __asm__ volatile("isb");
#endif
    Mm_MmuEnabledFlag = 0;
}

int Mm_MmuIsEnabled(void)
{
    return Mm_MmuEnabledFlag;
}
