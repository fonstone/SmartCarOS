/**
 * @file    Mm_Smmu.c
 * @brief   SMMU 实现：静态 STE/CD/页表池 + 三级映射 + 配置无效化。
 */

#include "Mm_Smmu.h"
#include <string.h>

#define MM_SMMU_STE_BYTES       ((size_t)64U)
#define MM_SMMU_CD_BYTES        ((size_t)64U)
#define MM_SMMU_TABLE_BYTES     ((size_t)4096U)
#define MM_SMMU_ENTRIES         ((size_t)512U)
#define MM_SMMU_STE_WORDS       ((size_t)8U)

/* SMMUv3 register offsets (minimal set used by this driver). */
#define MM_SMMU_CR0             ((uintptr_t)0x20U)
#define MM_SMMU_CR0ACK          ((uintptr_t)0x24U)
#define MM_SMMU_CR1             ((uintptr_t)0x28U)
#define MM_SMMU_CR2             ((uintptr_t)0x30U)
#define MM_SMMU_STRTAB_BASE     ((uintptr_t)0x80U)
#define MM_SMMU_STRTAB_BASE_CFG ((uintptr_t)0x88U)

#define MM_SMMU_CR0_SMMUEN      ((uint32_t)0x1U)

static uintptr_t Mm_SmmuBase;
static void *Mm_SmmuPool;
static size_t Mm_SmmuPoolBytes;
static size_t Mm_SmmuUsed;
static uint64_t *Mm_SmmuSteTable;
static int Mm_SmmuEnabledFlag;

static void *Mm_SmmuAlloc(size_t bytes, size_t align)
{
    uintptr_t base = (uintptr_t)Mm_SmmuPool;
    uintptr_t raw = base + (uintptr_t)Mm_SmmuUsed;
    uintptr_t aligned = (raw + (uintptr_t)(align - 1U)) &
                        ~(uintptr_t)(align - 1U);
    size_t offset = (size_t)(aligned - base);
    void *result;

    if ((Mm_SmmuPool == NULL) || (offset > Mm_SmmuPoolBytes) ||
        ((Mm_SmmuPoolBytes - offset) < bytes)) {
        return NULL;
    }
    result = (void *)((uint8_t *)Mm_SmmuPool + offset);
    Mm_SmmuUsed = offset + bytes;
    memset(result, 0, bytes);
    return result;
}

static uint64_t *Mm_SmmuAllocTable(void)
{
    return (uint64_t *)Mm_SmmuAlloc(MM_SMMU_TABLE_BYTES, 4096U);
}

static uint64_t *Mm_SmmuEnsureTable(uint64_t *entry)
{
    uint64_t *next;

    if ((*entry & 0x3ULL) == 0x3ULL) {
        return (uint64_t *)(uintptr_t)(*entry & 0x0000FFFFFFFFF000ULL);
    }
    next = Mm_SmmuAllocTable();
    if (next == NULL) {
        return NULL;
    }
    *entry = ((uint64_t)(uintptr_t)next & 0x0000FFFFFFFFF000ULL) | 0x3ULL;
    return next;
}

static uint64_t Mm_SmmuAttrBits(uint32_t attributes)
{
    uint64_t attrBits = 0x1ULL; /* valid */

    if ((attributes & MM_SMMU_ATTR_RO) != 0U) {
        attrBits |= (0x2ULL << 6);  /* AP[2:1] = RO */
    } else {
        attrBits |= (0x0ULL << 6);  /* RW */
    }
    if ((attributes & MM_SMMU_ATTR_XN) != 0U) {
        attrBits |= (0x1ULL << 54); /* UXN */
        attrBits |= (0x1ULL << 53); /* PXN */
    }
    attrBits |= (0x1ULL << 10);     /* AF */
    if ((attributes & MM_SMMU_ATTR_DEVICE) == 0U) {
        attrBits |= (0x3ULL << 8);  /* inner shareable */
    }
    return attrBits;
}

static int32_t Mm_SmmuMapPage(uint64_t *root, uint64_t iova, uint64_t pa,
                              uint32_t attributes)
{
    uint64_t *l2;
    uint64_t *l3;

    l2 = Mm_SmmuEnsureTable(&root[(iova >> 30U) & 0x1FFU]);
    if (l2 == NULL) {
        return -1;
    }
    l3 = Mm_SmmuEnsureTable(&l2[(iova >> 21U) & 0x1FFU]);
    if (l3 == NULL) {
        return -2;
    }

    l3[(iova >> 12U) & 0x1FFU] =
        (pa & 0x0000FFFFFFFFF000ULL) | Mm_SmmuAttrBits(attributes) |
        0x3ULL;
    return 0;
}

static void Mm_SmmuWriteCfg(void)
{
#if defined(__aarch64__)
    if (Mm_SmmuBase != 0U) {
        volatile uint32_t *cr0 =
            (volatile uint32_t *)(Mm_SmmuBase + MM_SMMU_CR0);
        volatile uint32_t *cr0ack =
            (volatile uint32_t *)(Mm_SmmuBase + MM_SMMU_CR0ACK);
        uint32_t wait = 1000U;

        __asm__ volatile("dsb sy" ::: "memory");
        *cr0 = *cr0 | MM_SMMU_CR0_SMMUEN;
        while (((*cr0ack & MM_SMMU_CR0_SMMUEN) == 0U) && (wait > 0U)) {
            --wait;
        }
        __asm__ volatile("dsb sy" ::: "memory");
    }
#endif
}

static void Mm_SmmuInvalidateCfg(uint32_t streamId)
{
#if defined(__aarch64__)
    if (Mm_SmmuBase != 0U) {
        volatile uint32_t *cr0 =
            (volatile uint32_t *)(Mm_SmmuBase + MM_SMMU_CR0);
        uint32_t wait = 1000U;

        /* Invalidate the configuration cache entry by toggling SMMUEN. */
        *cr0 = *cr0 & ~MM_SMMU_CR0_SMMUEN;
        while (((*cr0 & MM_SMMU_CR0_SMMUEN) != 0U) && (wait > 0U)) {
            --wait;
        }
        __asm__ volatile("dsb sy" ::: "memory");
        Mm_SmmuWriteCfg();
    }
#else
    (void)streamId;
#endif
}

int32_t Mm_SmmuInit(uintptr_t base, void *pool, size_t poolBytes)
{
    if ((pool == NULL) ||
        (poolBytes < (MM_SMMU_MAX_STREAMS * MM_SMMU_STE_BYTES))) {
        return -1;
    }

    Mm_SmmuBase = base;
    Mm_SmmuPool = pool;
    Mm_SmmuPoolBytes = poolBytes;
    Mm_SmmuUsed = 0U;
    Mm_SmmuEnabledFlag = 0;

    Mm_SmmuSteTable = (uint64_t *)Mm_SmmuAlloc(
        MM_SMMU_MAX_STREAMS * MM_SMMU_STE_BYTES, 64U);
    if (Mm_SmmuSteTable == NULL) {
        return -2;
    }
    return 0;
}

int32_t Mm_SmmuMap(uint32_t streamId, uint64_t iova, uint64_t pa,
                   uint64_t size, uint32_t attributes)
{
    uint64_t *ste;
    uint64_t *cd;
    uint64_t *ttb0;
    uint64_t offset;

    if ((Mm_SmmuSteTable == NULL) || (streamId >= MM_SMMU_MAX_STREAMS) ||
        (size == 0ULL)) {
        return -1;
    }
    if (((iova | pa | size) & (MM_SMMU_PAGE_SIZE - 1ULL)) != 0ULL) {
        return -2;
    }

    ste = &Mm_SmmuSteTable[(size_t)streamId * MM_SMMU_STE_WORDS];
    if ((ste[0] & 0x1ULL) == 0ULL) {
        cd = (uint64_t *)Mm_SmmuAlloc(MM_SMMU_CD_BYTES, 64U);
        if (cd == NULL) {
            return -3;
        }
        ttb0 = Mm_SmmuAllocTable();
        if (ttb0 == NULL) {
            return -4;
        }

        /* CD: T0SZ=16, TTB0 pointing at the stage-1 page table. */
        cd[0] = 0x1ULL;
        cd[1] = (uint64_t)(uintptr_t)ttb0;
        cd[2] = 0x0ULL;
        cd[3] = 0x0ULL;

        /* STE: Config=0b01 (stage-1), S1ContextPtr=CD. */
        ste[0] = 0x1ULL;
        ste[1] = (uint64_t)(uintptr_t)cd;
        ste[4] = 0x0ULL;
        Mm_SmmuWriteCfg();
        Mm_SmmuInvalidateCfg(streamId);
    }

    cd = (uint64_t *)(uintptr_t)ste[1];
    if (cd == NULL) {
        return -5;
    }
    ttb0 = (uint64_t *)(uintptr_t)cd[1];
    if (ttb0 == NULL) {
        return -5;
    }

    for (offset = 0ULL; offset < size; offset += MM_SMMU_PAGE_SIZE) {
        int32_t ret = Mm_SmmuMapPage(ttb0, iova + offset, pa + offset,
                                     attributes);
        if (ret != 0) {
            return ret;
        }
    }
    Mm_SmmuInvalidateCfg(streamId);
    return 0;
}

int32_t Mm_SmmuUnmap(uint32_t streamId, uint64_t iova, uint64_t size)
{
    uint64_t *ste;
    uint64_t *cd;
    uint64_t *ttb0;
    uint64_t *l2;
    uint64_t *l3;
    uint64_t offset;

    if ((Mm_SmmuSteTable == NULL) || (streamId >= MM_SMMU_MAX_STREAMS) ||
        (size == 0ULL)) {
        return -1;
    }
    if (((iova | size) & (MM_SMMU_PAGE_SIZE - 1ULL)) != 0ULL) {
        return -2;
    }

    ste = &Mm_SmmuSteTable[(size_t)streamId * MM_SMMU_STE_WORDS];
    if ((ste[0] & 0x1ULL) == 0ULL) {
        return 0;
    }
    cd = (uint64_t *)(uintptr_t)ste[1];
    if (cd == NULL) {
        return 0;
    }
    ttb0 = (uint64_t *)(uintptr_t)cd[1];
    if (ttb0 == NULL) {
        return 0;
    }

    for (offset = 0ULL; offset < size; offset += MM_SMMU_PAGE_SIZE) {
        uint64_t va = iova + offset;
        uint64_t *entry = &ttb0[(va >> 30U) & 0x1FFU];
        if ((*entry & 0x3ULL) != 0x3ULL) {
            continue;
        }
        l2 = (uint64_t *)(uintptr_t)(*entry & 0x0000FFFFFFFFF000ULL);
        entry = &l2[(va >> 21U) & 0x1FFU];
        if ((*entry & 0x3ULL) != 0x3ULL) {
            continue;
        }
        l3 = (uint64_t *)(uintptr_t)(*entry & 0x0000FFFFFFFFF000ULL);
        l3[(va >> 12U) & 0x1FFU] = 0ULL;
    }
    Mm_SmmuInvalidateCfg(streamId);
    return 0;
}

int32_t Mm_SmmuQuery(uint32_t streamId, uint64_t iova, uint64_t *p_pa,
                     uint32_t *p_attributes)
{
    uint64_t *ste;
    uint64_t *cd;
    uint64_t *ttb0;
    uint64_t *l2;
    uint64_t *l3;
    uint64_t entry;
    uint32_t attrs = 0U;

    if ((Mm_SmmuSteTable == NULL) || (streamId >= MM_SMMU_MAX_STREAMS)) {
        return -1;
    }
    ste = &Mm_SmmuSteTable[(size_t)streamId * MM_SMMU_STE_WORDS];
    if ((ste[0] & 0x1ULL) == 0ULL) {
        return -2;
    }
    cd = (uint64_t *)(uintptr_t)ste[1];
    if (cd == NULL) {
        return -3;
    }
    ttb0 = (uint64_t *)(uintptr_t)cd[1];
    if (ttb0 == NULL) {
        return -4;
    }
    entry = ttb0[(iova >> 30U) & 0x1FFU];
    if ((entry & 0x3ULL) != 0x3ULL) {
        return -5;
    }
    l2 = (uint64_t *)(uintptr_t)(entry & 0x0000FFFFFFFFF000ULL);
    entry = l2[(iova >> 21U) & 0x1FFU];
    if ((entry & 0x3ULL) != 0x3ULL) {
        return -6;
    }
    l3 = (uint64_t *)(uintptr_t)(entry & 0x0000FFFFFFFFF000ULL);
    entry = l3[(iova >> 12U) & 0x1FFU];
    if ((entry & 0x1ULL) == 0ULL) {
        return -7;
    }
    if (p_pa != NULL) {
        *p_pa = (entry & 0x0000FFFFFFFFF000ULL) |
                (iova & (MM_SMMU_PAGE_SIZE - 1ULL));
    }
    if (((entry >> 7U) & 0x1ULL) != 0ULL) {
        attrs |= MM_SMMU_ATTR_RO;
    } else {
        attrs |= MM_SMMU_ATTR_RW;
    }
    if ((((entry >> 53U) & 0x1ULL) != 0ULL) ||
        (((entry >> 54U) & 0x1ULL) != 0ULL)) {
        attrs |= MM_SMMU_ATTR_XN;
    }
    if (((entry >> 8U) & 0x3ULL) == 0ULL) {
        attrs |= MM_SMMU_ATTR_DEVICE;
    }
    if (p_attributes != NULL) {
        *p_attributes = attrs;
    }
    return 0;
}

int32_t Mm_SmmuEnable(void)
{
#if defined(__aarch64__)
    if (Mm_SmmuBase != 0U) {
        volatile uint32_t *reg;
        uint64_t stePa = (uint64_t)(uintptr_t)Mm_SmmuSteTable;
        uint32_t cfg = (uint32_t)((MM_SMMU_MAX_STREAMS == 64U) ? 6U : 5U);

        reg = (volatile uint32_t *)(Mm_SmmuBase + MM_SMMU_STRTAB_BASE);
        *reg = (uint32_t)(stePa & 0xFFFFFFFFULL);
        *(reg + 1) = (uint32_t)(stePa >> 32U);

        reg = (volatile uint32_t *)(Mm_SmmuBase + MM_SMMU_STRTAB_BASE_CFG);
        *reg = cfg;

        Mm_SmmuWriteCfg();
        Mm_SmmuInvalidateCfg(0U);
    }
#endif
    Mm_SmmuEnabledFlag = 1;
    return 0;
}

int32_t Mm_SmmuDisable(void)
{
#if defined(__aarch64__)
    if (Mm_SmmuBase != 0U) {
        volatile uint32_t *reg =
            (volatile uint32_t *)(Mm_SmmuBase + MM_SMMU_CR0);
        uint32_t wait = 1000U;

        *reg &= ~MM_SMMU_CR0_SMMUEN;
        while (((*reg & MM_SMMU_CR0_SMMUEN) != 0U) && (wait > 0U)) {
            --wait;
        }
        __asm__ volatile("dsb sy" ::: "memory");
    }
#endif
    Mm_SmmuEnabledFlag = 0;
    return 0;
}

int Mm_SmmuIsEnabled(void)
{
    return Mm_SmmuEnabledFlag;
}

volatile uint64_t *Mm_SmmuGetSte(uint32_t streamId)
{
    if ((Mm_SmmuSteTable == NULL) || (streamId >= MM_SMMU_MAX_STREAMS)) {
        return NULL;
    }
    return &Mm_SmmuSteTable[(size_t)streamId * MM_SMMU_STE_WORDS];
}

volatile uint64_t *Mm_SmmuGetCd(uint32_t streamId)
{
    volatile uint64_t *ste = Mm_SmmuGetSte(streamId);

    if ((ste == NULL) || ((ste[0] & 0x1ULL) == 0ULL)) {
        return NULL;
    }
    return (volatile uint64_t *)(uintptr_t)ste[1];
}
