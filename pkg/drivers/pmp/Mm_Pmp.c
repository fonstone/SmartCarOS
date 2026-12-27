/**
 * @file    Mm_Pmp.c
 * @brief   PMP 实现：区域表 + RISC-V 默认寄存器编程 + 弱 HAL。
 */

#include "Mm_Pmp.h"

#if defined(__GNUC__)
#define MM_PMP_WEAK     __attribute__((weak))
#else
#define MM_PMP_WEAK
#endif

static Mm_PmpRegionType Mm_PmpRegions[MM_PMP_MAX_REGIONS];
static int Mm_PmpEnabledFlag;

#if defined(__riscv)
static inline void Mm_PmpWriteAddr(uint8_t index, uintptr_t value)
{
    switch (index) {
    case 0U: __asm__ volatile("csrw pmpaddr0, %0" : : "r"(value)); break;
    case 1U: __asm__ volatile("csrw pmpaddr1, %0" : : "r"(value)); break;
    case 2U: __asm__ volatile("csrw pmpaddr2, %0" : : "r"(value)); break;
    case 3U: __asm__ volatile("csrw pmpaddr3, %0" : : "r"(value)); break;
    case 4U: __asm__ volatile("csrw pmpaddr4, %0" : : "r"(value)); break;
    case 5U: __asm__ volatile("csrw pmpaddr5, %0" : : "r"(value)); break;
    case 6U: __asm__ volatile("csrw pmpaddr6, %0" : : "r"(value)); break;
    case 7U: __asm__ volatile("csrw pmpaddr7, %0" : : "r"(value)); break;
    case 8U: __asm__ volatile("csrw pmpaddr8, %0" : : "r"(value)); break;
    case 9U: __asm__ volatile("csrw pmpaddr9, %0" : : "r"(value)); break;
    case 10U: __asm__ volatile("csrw pmpaddr10, %0" : : "r"(value)); break;
    case 11U: __asm__ volatile("csrw pmpaddr11, %0" : : "r"(value)); break;
    case 12U: __asm__ volatile("csrw pmpaddr12, %0" : : "r"(value)); break;
    case 13U: __asm__ volatile("csrw pmpaddr13, %0" : : "r"(value)); break;
    case 14U: __asm__ volatile("csrw pmpaddr14, %0" : : "r"(value)); break;
    case 15U: __asm__ volatile("csrw pmpaddr15, %0" : : "r"(value)); break;
    default: break;
    }
}

static inline uint32_t Mm_PmpReadCfg(uint8_t group)
{
    uint32_t value = 0U;

    switch (group) {
    case 0U: __asm__ volatile("csrr %0, pmpcfg0" : "=r"(value)); break;
    case 1U: __asm__ volatile("csrr %0, pmpcfg1" : "=r"(value)); break;
    case 2U: __asm__ volatile("csrr %0, pmpcfg2" : "=r"(value)); break;
    case 3U: __asm__ volatile("csrr %0, pmpcfg3" : "=r"(value)); break;
    default: break;
    }
    return value;
}

static inline void Mm_PmpWriteCfg(uint8_t group, uint32_t value)
{
    switch (group) {
    case 0U: __asm__ volatile("csrw pmpcfg0, %0" : : "r"(value)); break;
    case 1U: __asm__ volatile("csrw pmpcfg1, %0" : : "r"(value)); break;
    case 2U: __asm__ volatile("csrw pmpcfg2, %0" : : "r"(value)); break;
    case 3U: __asm__ volatile("csrw pmpcfg3, %0" : : "r"(value)); break;
    default: break;
    }
}
#endif

MM_PMP_WEAK int32_t Mm_PmpHalProgram(uint8_t index, uintptr_t base,
                                     uint32_t size, uint32_t attributes)
{
#if defined(__riscv)
    uint32_t cfg;
    uintptr_t napot;
    uintptr_t unit = (uintptr_t)(size >> 3U);
    uint8_t group;
    uint32_t shift;
    uint32_t oldCfg;

    if ((index >= MM_PMP_MAX_REGIONS) || (size == 0U) ||
        ((size & (size - 1U)) != 0U) || (size < 8U) ||
        ((base & (uintptr_t)(size - 1U)) != 0U)) {
        return -1;
    }

    /* NAPOT encoding: base>>2 OR ((size>>3)-1), low bits cleared. */
    napot = (uintptr_t)(((base >> 2U) &
                         ~(uintptr_t)(unit - 1U)) | (unit - 1U));
    Mm_PmpWriteAddr(index, napot);

    if ((attributes & MM_PMP_ATTR_NAPOT) != 0U) {
        cfg = 3U; /* A=NAPOT */
    } else {
        cfg = 1U; /* A=TOR */
    }
    if ((attributes & MM_PMP_ATTR_R) != 0U) { cfg |= (1UL << 1U); }
    if ((attributes & MM_PMP_ATTR_W) != 0U) { cfg |= (1UL << 2U); }
    if ((attributes & MM_PMP_ATTR_X) != 0U) { cfg |= (1UL << 3U); }

    group = (uint8_t)(index / 4U);
    shift = (uint32_t)((index % 4U) * 8U);
    oldCfg = Mm_PmpReadCfg(group);
    oldCfg &= ~((uint32_t)0xFFUL << shift);
    oldCfg |= ((uint32_t)cfg << shift);
    Mm_PmpWriteCfg(group, oldCfg);
    __asm__ volatile("fence iorw, iorw" ::: "memory");
    return 0;
#else
    (void)index;
    (void)base;
    (void)size;
    (void)attributes;
    return 0;
#endif
}

MM_PMP_WEAK int32_t Mm_PmpHalClearRegion(uint8_t index)
{
#if defined(__riscv)
    uint8_t group;
    uint32_t shift;
    uint32_t oldCfg;

    if (index >= MM_PMP_MAX_REGIONS) {
        return -1;
    }
    Mm_PmpWriteAddr(index, 0U);
    group = (uint8_t)(index / 4U);
    shift = (uint32_t)((index % 4U) * 8U);
    oldCfg = Mm_PmpReadCfg(group);
    oldCfg &= ~((uint32_t)0xFFUL << shift);
    Mm_PmpWriteCfg(group, oldCfg);
    __asm__ volatile("fence iorw, iorw" ::: "memory");
#else
    (void)index;
#endif
    return 0;
}

MM_PMP_WEAK int32_t Mm_PmpHalEnable(void)
{
    return 0;
}

MM_PMP_WEAK int32_t Mm_PmpHalDisable(void)
{
    return 0;
}

MM_PMP_WEAK int32_t Mm_PmpHalGetAppRegion(uint8_t appId, uint8_t index,
                                          uintptr_t *base, uint32_t *size,
                                          uint32_t *attributes)
{
    (void)appId;
    (void)index;
    (void)base;
    (void)size;
    (void)attributes;
    return -1;
}

int32_t Mm_PmpInit(void)
{
    uint8_t i;

    for (i = 0U; i < MM_PMP_MAX_REGIONS; ++i) {
        Mm_PmpRegions[i].base = 0U;
        Mm_PmpRegions[i].size = 0U;
        Mm_PmpRegions[i].attributes = MM_PMP_ATTR_R | MM_PMP_ATTR_W;
        Mm_PmpRegions[i].enabled = 0U;
        (void)Mm_PmpHalClearRegion(i);
    }
    Mm_PmpEnabledFlag = 0;
    return 0;
}

int32_t Mm_PmpSetRegion(uint8_t index, uintptr_t base, uint32_t size,
                        uint32_t attributes)
{
    if ((index >= MM_PMP_MAX_REGIONS) || (size == 0U) ||
        ((size & (size - 1U)) != 0U) ||
        ((base & (uintptr_t)(size - 1U)) != 0U)) {
        return -1;
    }

    Mm_PmpRegions[index].base = base;
    Mm_PmpRegions[index].size = size;
    Mm_PmpRegions[index].attributes = attributes;
    Mm_PmpRegions[index].enabled = 1U;

    return Mm_PmpHalProgram(index, base, size, attributes);
}

int32_t Mm_PmpClearRegion(uint8_t index)
{
    if (index >= MM_PMP_MAX_REGIONS) {
        return -1;
    }
    Mm_PmpRegions[index].base = 0U;
    Mm_PmpRegions[index].size = 0U;
    Mm_PmpRegions[index].attributes = 0U;
    Mm_PmpRegions[index].enabled = 0U;
    return Mm_PmpHalClearRegion(index);
}

int32_t Mm_PmpEnable(void)
{
    if (Mm_PmpHalEnable() != 0) {
        return -1;
    }
    Mm_PmpEnabledFlag = 1;
    return 0;
}

int32_t Mm_PmpDisable(void)
{
    if (Mm_PmpHalDisable() != 0) {
        return -1;
    }
    Mm_PmpEnabledFlag = 0;
    return 0;
}

int Mm_PmpIsEnabled(void)
{
    return Mm_PmpEnabledFlag;
}

int32_t Mm_PmpSwitchApp(uint8_t appId)
{
    uint8_t index;
    uintptr_t base;
    uint32_t size;
    uint32_t attributes;
    int32_t ret;
    uint8_t configured = 0U;

    for (index = 0U; index < MM_PMP_MAX_REGIONS; ++index) {
        ret = Mm_PmpHalGetAppRegion(appId, index, &base, &size, &attributes);
        if (ret != 0) {
            break;
        }
        ret = Mm_PmpSetRegion(index, base, size, attributes);
        if (ret != 0) {
            return ret;
        }
        configured = (uint8_t)(index + 1U);
    }
    if (configured == 0U) {
        return -1;
    }
    for (index = configured; index < MM_PMP_MAX_REGIONS; ++index) {
        (void)Mm_PmpClearRegion(index);
    }
    return 0;
}

const Mm_PmpRegionType *Mm_PmpGetRegion(uint8_t index)
{
    if (index >= MM_PMP_MAX_REGIONS) {
        return NULL;
    }
    return &Mm_PmpRegions[index];
}
