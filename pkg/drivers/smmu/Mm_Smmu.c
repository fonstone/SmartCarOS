/**
 * @file    Mm_Smmu.c
 * @brief   SMMU 实现：静态 STE/CD/页表池 + 两级映射 + 寄存器编程。
 */

#include "Mm_Smmu.h"
#include <string.h>

#define MM_SMMU_STE_BYTES       ((size_t)64U)
#define MM_SMMU_CD_BYTES        ((size_t)64U)
#define MM_SMMU_TABLE_BYTES     ((size_t)4096U)
#define MM_SMMU_ENTRIES         ((size_t)512U)

/* SMMUv3 寄存器偏移（最小集合）。 */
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

/**
 * @brief  从池中分配对齐块。
 */
static void *Mm_SmmuAlloc(size_t bytes)
{
    size_t aligned = (bytes + 63U) & ~((size_t)63U);
    void *result;

    if ((Mm_SmmuPool == NULL) || ((Mm_SmmuUsed + aligned) > Mm_SmmuPoolBytes)) {
        return NULL;
    }
    result = (void *)((uint8_t *)Mm_SmmuPool + Mm_SmmuUsed);
    Mm_SmmuUsed += aligned;
    memset(result, 0, aligned);
    return result;
}

/**
 * @brief  分配清零页表。
 */
static uint64_t *Mm_SmmuAllocTable(void)
{
    return (uint64_t *)Mm_SmmuAlloc(MM_SMMU_TABLE_BYTES);
}

/**
 * @brief  取得或创建下一级页表。
 */
static uint64_t *Mm_SmmuEnsureTable(uint64_t *entry)
{
    uint64_t *next;

    if ((*entry & 0x1ULL) == 0ULL) {
        next = Mm_SmmuAllocTable();
        if (next == NULL) {
            return NULL;
        }
        *entry = ((uint64_t)(uintptr_t)next & 0x0000FFFFFFFFF000ULL) | 0x3ULL;
        return next;
    }
    return (uint64_t *)(uintptr_t)(*entry & 0x0000FFFFFFFFF000ULL);
}

/**
 * @brief  写入 4KB 页表项。
 */
static int32_t Mm_SmmuMapPage(uint64_t *root, uint64_t iova, uint64_t pa,
                              uint32_t attributes)
{
    uint64_t *l2;
    uint64_t *l3;
    uint64_t attrBits = 0x1ULL;   /* valid */

    if ((attributes & MM_SMMU_ATTR_RO) != 0U) {
        attrBits |= (0x2ULL << 6);  /* AP[2:1] = RO */
    } else {
        attrBits |= (0x0ULL << 6);  /* RW */
    }
    if ((attributes & MM_SMMU_ATTR_XN) != 0U) {
        attrBits |= (0x1ULL << 54); /* UXN */
        attrBits |= (0x1ULL << 53); /* PXN */
    }
    if ((attributes & MM_SMMU_ATTR_DEVICE) == 0U) {
        attrBits |= (0x1ULL << 10); /* AF */
        attrBits |= (0x3ULL << 8);  /* inner shareable */
    } else {
        attrBits |= (0x1ULL << 10);
    }

    l2 = Mm_SmmuEnsureTable(&root[(iova >> 30U) & 0x1FFU]);
    if (l2 == NULL) {
        return -1;
    }
    l3 = Mm_SmmuEnsureTable(&l2[(iova >> 21U) & 0x1FFU]);
    if (l3 == NULL) {
        return -2;
    }

    l3[(iova >> 12U) & 0x1FFU] =
        (pa & 0x0000FFFFFFFFF000ULL) | attrBits | 0x3ULL;
    return 0;
}

int32_t Mm_SmmuInit(uintptr_t base, void *pool, size_t poolBytes)
{
    if ((pool == NULL) || (poolBytes < (MM_SMMU_MAX_STREAMS * MM_SMMU_STE_BYTES))) {
        return -1;
    }

    Mm_SmmuBase = base;
    Mm_SmmuPool = pool;
    Mm_SmmuPoolBytes = poolBytes;
    Mm_SmmuUsed = 0U;
    Mm_SmmuEnabledFlag = 0;

    Mm_SmmuSteTable = (uint64_t *)Mm_SmmuAlloc(MM_SMMU_MAX_STREAMS * MM_SMMU_STE_BYTES);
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

    ste = &Mm_SmmuSteTable[(size_t)streamId * 8U];
    if ((ste[0] & 0x1ULL) == 0ULL) {
        cd = (uint64_t *)Mm_SmmuAlloc(MM_SMMU_CD_BYTES);
        if (cd == NULL) {
            return -3;
        }
        ttb0 = Mm_SmmuAllocTable();
        if (ttb0 == NULL) {
            return -4;
        }

        /* CD：T0SZ=16，TTB0 指向 stage-1 页表。 */
        cd[0] = 0x1ULL;                         /* T0SZ / valid */
        cd[1] = (uint64_t)(uintptr_t)ttb0;      /* TTB0 */
        cd[2] = 0x0ULL;
        cd[3] = 0x0ULL;

        /* STE：Config=0b01（stage-1），S1ContextPtr=CD。 */
        ste[0] = 0x1ULL;
        ste[1] = (uint64_t)(uintptr_t)cd;
        ste[4] = 0x0ULL;
    }

    ttb0 = (uint64_t *)(uintptr_t)ste[1];
    if (ttb0 == NULL) {
        return -5;
    }
    /* CD 中保存页表基址，ste[1] 指向 CD。 */
    cd = (uint64_t *)(uintptr_t)ste[1];
    ttb0 = (uint64_t *)(uintptr_t)cd[1];

    for (offset = 0ULL; offset < size; offset += MM_SMMU_PAGE_SIZE) {
        int32_t ret = Mm_SmmuMapPage(ttb0, iova + offset, pa + offset, attributes);
        if (ret != 0) {
            return ret;
        }
    }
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

    if ((Mm_SmmuSteTable == NULL) || (streamId >= MM_SMMU_MAX_STREAMS)) {
        return -1;
    }

    ste = &Mm_SmmuSteTable[(size_t)streamId * 8U];
    if ((ste[0] & 0x1ULL) == 0ULL) {
        return 0;
    }
    cd = (uint64_t *)(uintptr_t)ste[1];
    ttb0 = (uint64_t *)(uintptr_t)cd[1];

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

        reg = (volatile uint32_t *)(Mm_SmmuBase + MM_SMMU_CR0);
        *reg |= MM_SMMU_CR0_SMMUEN;

        __asm__ volatile("dsb sy" ::: "memory");
    }
#endif
    Mm_SmmuEnabledFlag = 1;
    return 0;
}

int32_t Mm_SmmuDisable(void)
{
#if defined(__aarch64__)
    if (Mm_SmmuBase != 0U) {
        volatile uint32_t *reg = (volatile uint32_t *)(Mm_SmmuBase + MM_SMMU_CR0);
        *reg &= ~MM_SMMU_CR0_SMMUEN;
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
    return &Mm_SmmuSteTable[(size_t)streamId * 8U];
}
