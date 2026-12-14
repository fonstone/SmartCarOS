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

    if ((size == 0U) || ((size & (size - 1U)) != 0U)) {
        return -1;
    }

    /* NAPOT 编码：base 以 size 对齐时写入 (base/size*2)+1 的简化形式。 */
    napot = (uintptr_t)((base >> 2U) | ((uintptr_t)(size >> 3U)));
    Mm_PmpWriteAddr(index, napot);

    cfg = (attributes & MM_PMP_ATTR_NAPOT) != 0U ? 3U : 1U;
    if ((attributes & MM_PMP_ATTR_R) != 0U) { cfg |= (1U << 1U); }
    if ((attributes & MM_PMP_ATTR_W) != 0U) { cfg |= (1U << 2U); }
    if ((attributes & MM_PMP_ATTR_X) != 0U) { cfg |= (1U << 3U); }

    if (index < 8U) {
        uintptr_t oldCfg;
        __asm__ volatile("csrr %0, pmpcfg0" : "=r"(oldCfg));
        oldCfg &= ~((uintptr_t)0xFFUL << (index * 8U));
        oldCfg |= ((uintptr_t)cfg << (index * 8U));
        __asm__ volatile("csrw pmpcfg0, %0" : : "r"(oldCfg));
    }
    __asm__ volatile("sfence.vma" ::: "memory");
    return 0;
#else
    (void)index;
    (void)base;
    (void)size;
    (void)attributes;
    return 0;
#endif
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
    }
    Mm_PmpEnabledFlag = 0;
    return 0;
}

int32_t Mm_PmpSetRegion(uint8_t index, uintptr_t base, uint32_t size,
                        uint32_t attributes)
{
    if ((index >= MM_PMP_MAX_REGIONS) || (size == 0U) ||
        ((size & (size - 1U)) != 0U)) {
        return -1;
    }

    Mm_PmpRegions[index].base = base;
    Mm_PmpRegions[index].size = size;
    Mm_PmpRegions[index].attributes = attributes;
    Mm_PmpRegions[index].enabled = 1U;

    return Mm_PmpHalProgram(index, base, size, attributes);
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

    for (index = 0U; index < MM_PMP_MAX_REGIONS; ++index) {
        ret = Mm_PmpHalGetAppRegion(appId, index, &base, &size, &attributes);
        if (ret != 0) {
            if (index == 0U) {
                return -1;
            }
            break;
        }
        ret = Mm_PmpSetRegion(index, base, size, attributes);
        if (ret != 0) {
            return ret;
        }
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
