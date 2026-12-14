/**
 * @file    Mm_Mmu.c
 * @brief   MMU 实现：静态页表池 + 三级映射 + 拆分/失效。
 */

#include "Mm_Mmu.h"
#include <string.h>

#define MM_MAX_TABLES       ((size_t)32U)
#define MM_ENTRIES          ((size_t)512U)
#define MM_TABLE_BYTES      ((size_t)4096U)
#define MM_L1_INDEX(va)     ((size_t)(((va) >> 30U) & 0x1FFU))
#define MM_L2_INDEX(va)     ((size_t)(((va) >> 21U) & 0x1FFU))
#define MM_L3_INDEX(va)     ((size_t)(((va) >> 12U) & 0x1FFU))

static Mm_MmuEntryType *Mm_MmuPool;
static size_t Mm_MmuPoolTables;
static size_t Mm_MmuNextTable;
static Mm_MmuEntryType *Mm_MmuRoot;
static int Mm_MmuEnabledFlag;

/**
 * @brief  分配一个清零页表。
 */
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

/**
 * @brief  由表项取得下一级表地址。
 */
static Mm_MmuEntryType *Mm_MmuNextTableOf(Mm_MmuEntryType entry)
{
    return (Mm_MmuEntryType *)(uintptr_t)(entry & MM_ADDR_MASK);
}

/**
 * @brief  确保某级表存在；若遇到 block 则拆分。
 */
static Mm_MmuEntryType *Mm_MmuEnsureTable(Mm_MmuEntryType *entry,
                                          uint64_t base, uint64_t blockSize)
{
    Mm_MmuEntryType *next;

    if ((*entry & MM_DESC_VALID) == 0ULL) {
        next = Mm_MmuAllocTable();
        if (next == NULL) {
            return NULL;
        }
        *entry = ((Mm_MmuEntryType)(uintptr_t)next & MM_ADDR_MASK) | MM_DESC_TABLE;
        return next;
    }

    if ((*entry & MM_DESC_TABLE) == MM_DESC_TABLE) {
        return Mm_MmuNextTableOf(*entry);
    }

    /* 当前是 block：分配下一级表并逐项拆分。 */
    next = Mm_MmuAllocTable();
    if (next == NULL) {
        return NULL;
    }

    {
        uint32_t attr = (uint32_t)(*entry & ~MM_ADDR_MASK);
        uint64_t blockBase = *entry & MM_ADDR_MASK;
        uint64_t childSize = blockSize / (uint64_t)MM_ENTRIES;
        size_t i;

        for (i = 0U; i < MM_ENTRIES; ++i) {
            uint64_t pa = blockBase + ((uint64_t)i * childSize);
            if ((*entry & MM_DESC_BLOCK) == MM_DESC_BLOCK) {
                next[i] = (pa & MM_ADDR_MASK) | (uint64_t)attr | MM_DESC_BLOCK;
            }
        }
    }

    *entry = ((Mm_MmuEntryType)(uintptr_t)next & MM_ADDR_MASK) | MM_DESC_TABLE;
    (void)base;
    return next;
}

/**
 * @brief  写入单个 4KB 页映射。
 */
static int32_t Mm_MmuMapPage(Mm_MmuEntryType *root, uint64_t virt, uint64_t phys,
                             uint32_t attributes)
{
    Mm_MmuEntryType *l2;
    Mm_MmuEntryType *l3;

    l2 = Mm_MmuEnsureTable(&root[MM_L1_INDEX(virt)], 0ULL, MM_BLOCK_SIZE_1G);
    if (l2 == NULL) {
        return -1;
    }
    l3 = Mm_MmuEnsureTable(&l2[MM_L2_INDEX(virt)], 0ULL, MM_BLOCK_SIZE_2M);
    if (l3 == NULL) {
        return -2;
    }

    l3[MM_L3_INDEX(virt)] = (phys & MM_ADDR_MASK) | (uint64_t)attributes | MM_DESC_PAGE;
    return 0;
}

int32_t Mm_MmuInit(void *pool, size_t poolBytes)
{
    if ((pool == NULL) || ((poolBytes % MM_TABLE_BYTES) != 0U)) {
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
                  uint32_t attributes)
{
    uint64_t offset;

    if ((Mm_MmuRoot == NULL) || (size == 0ULL)) {
        return -1;
    }
    if (((virt | phys | size) & (MM_PAGE_SIZE - 1ULL)) != 0ULL) {
        return -2;
    }

    for (offset = 0ULL; offset < size; offset += MM_PAGE_SIZE) {
        int32_t ret = Mm_MmuMapPage(Mm_MmuRoot, virt + offset, phys + offset,
                                    attributes);
        if (ret != 0) {
            return ret;
        }
    }
    return 0;
}

/**
 * @brief  取得映射叶子表项（若已存在）。
 */
static Mm_MmuEntryType *Mm_MmuFindLeaf(uint64_t virt)
{
    Mm_MmuEntryType *entry;
    Mm_MmuEntryType *l2;
    Mm_MmuEntryType *l3;

    if (Mm_MmuRoot == NULL) {
        return NULL;
    }

    entry = &Mm_MmuRoot[MM_L1_INDEX(virt)];
    if ((*entry & MM_DESC_TABLE) != MM_DESC_TABLE) {
        return NULL;
    }
    l2 = Mm_MmuNextTableOf(*entry);

    entry = &l2[MM_L2_INDEX(virt)];
    if ((*entry & MM_DESC_TABLE) != MM_DESC_TABLE) {
        return entry;
    }
    l3 = Mm_MmuNextTableOf(*entry);
    return &l3[MM_L3_INDEX(virt)];
}

int32_t Mm_MmuUpdateMap(uint64_t virt, uint64_t size, uint32_t attributes)
{
    uint64_t offset;

    if ((Mm_MmuRoot == NULL) || (size == 0ULL)) {
        return -1;
    }

    for (offset = 0ULL; offset < size; offset += MM_PAGE_SIZE) {
        Mm_MmuEntryType *leaf = Mm_MmuFindLeaf(virt + offset);
        if (leaf == NULL) {
            return -2;
        }
        *leaf = (*leaf & MM_ADDR_MASK) | (uint64_t)attributes |
                (*leaf & MM_DESC_PAGE);
    }
    return 0;
}

int32_t Mm_MmuUnmap(uint64_t virt, uint64_t size)
{
    uint64_t offset;

    if ((Mm_MmuRoot == NULL) || (size == 0ULL)) {
        return -1;
    }

    for (offset = 0ULL; offset < size; offset += MM_PAGE_SIZE) {
        Mm_MmuEntryType *leaf = Mm_MmuFindLeaf(virt + offset);
        if (leaf != NULL) {
            *leaf = 0ULL;
        }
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
    uint64_t mair = (0x00ULL) | (0xFFULL << 8) | (0xAAULL << 16) | (0x44ULL << 24);
    uint64_t tcr = (16ULL << 0) | (16ULL << 16) | (1ULL << 8) | (1ULL << 10) |
                   (3ULL << 12) | (0ULL << 14) | (1ULL << 23) | (1ULL << 31);
    uint64_t sctlr;
    uint64_t ttbr = (uint64_t)(uintptr_t)Mm_MmuRoot;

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
