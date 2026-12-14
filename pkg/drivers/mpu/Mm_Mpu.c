/**
 * @file    Mm_Mpu.c
 * @brief   MPU 实现：区域表 + ARMv7-M 默认寄存器编程 + 弱 HAL。
 */

#include "Mm_Mpu.h"

#if defined(__GNUC__)
#define MM_MPU_WEAK     __attribute__((weak))
#else
#define MM_MPU_WEAK
#endif

static Mm_MpuRegionType Mm_MpuRegions[MM_MPU_MAX_REGIONS];
static int Mm_MpuEnabledFlag;

#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__)
#define MM_MPU_TYPE     (*(volatile uint32_t *)0xE000ED90UL)
#define MM_MPU_CTRL     (*(volatile uint32_t *)0xE000ED94UL)
#define MM_MPU_RNR      (*(volatile uint32_t *)0xE000ED98UL)
#define MM_MPU_RBAR     (*(volatile uint32_t *)0xE000ED9CUL)
#define MM_MPU_RASR     (*(volatile uint32_t *)0xE000EDA0UL)

/**
 * @brief  计算 MPU size 字段（2^(size+1)）。
 */
static uint32_t Mm_MpuSizeField(uint32_t size)
{
    uint32_t field = 0U;
    uint32_t value = size;

    while ((value > 1U) && (field < 31U)) {
        value >>= 1U;
        ++field;
    }
    return field;
}
#endif

MM_MPU_WEAK int32_t Mm_MpuHalProgram(uint8_t index, uintptr_t base,
                                     uint32_t size, uint32_t attributes)
{
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__)
    uint32_t rasr;
    uint32_t sizeField = Mm_MpuSizeField(size);

    MM_MPU_RNR = (uint32_t)index;
    MM_MPU_RBAR = (uint32_t)base;

    rasr = ((sizeField - 1U) << 1U) | ((uint32_t)1UL << 0U);
    if ((attributes & MM_MPU_ATTR_XN) != 0U) {
        rasr |= ((uint32_t)1UL << 28U);
    }
    if ((attributes & MM_MPU_ATTR_RW) != 0U) {
        rasr |= ((uint32_t)1UL << 24U) | ((uint32_t)1UL << 26U);
    } else {
        rasr |= ((uint32_t)1UL << 24U) | ((uint32_t)1UL << 26U) |
                ((uint32_t)1UL << 27U);
    }
    if ((attributes & MM_MPU_ATTR_DEVICE) != 0U) {
        rasr |= ((uint32_t)1UL << 16U);   /* TEX=1, C=B=0 -> device */
    } else {
        rasr |= ((uint32_t)1UL << 17U) | ((uint32_t)1UL << 18U);
    }
    MM_MPU_RASR = rasr;
    return 0;
#else
    (void)index;
    (void)base;
    (void)size;
    (void)attributes;
    return 0;
#endif
}

MM_MPU_WEAK int32_t Mm_MpuHalEnable(void)
{
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__)
    MM_MPU_CTRL = ((uint32_t)1UL << 0U) | ((uint32_t)1UL << 2U);
    __asm__ volatile("dsb\n\tisb" ::: "memory");
#endif
    return 0;
}

MM_MPU_WEAK int32_t Mm_MpuHalDisable(void)
{
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__)
    MM_MPU_CTRL = 0U;
    __asm__ volatile("dsb\n\tisb" ::: "memory");
#endif
    return 0;
}

MM_MPU_WEAK int32_t Mm_MpuHalGetAppRegion(uint8_t appId, uint8_t index,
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

int32_t Mm_MpuInit(void)
{
    uint8_t i;

    for (i = 0U; i < MM_MPU_MAX_REGIONS; ++i) {
        Mm_MpuRegions[i].base = 0U;
        Mm_MpuRegions[i].size = 0U;
        Mm_MpuRegions[i].attributes = MM_MPU_ATTR_RW;
        Mm_MpuRegions[i].enabled = 0U;
    }
    Mm_MpuEnabledFlag = 0;
    return 0;
}

int32_t Mm_MpuSetRegion(uint8_t index, uintptr_t base, uint32_t size,
                        uint32_t attributes)
{
    if ((index >= MM_MPU_MAX_REGIONS) || (size == 0U) ||
        ((base & (size - 1U)) != 0U)) {
        return -1;
    }

    Mm_MpuRegions[index].base = base;
    Mm_MpuRegions[index].size = size;
    Mm_MpuRegions[index].attributes = attributes;
    Mm_MpuRegions[index].enabled = 1U;

    return Mm_MpuHalProgram(index, base, size, attributes);
}

int32_t Mm_MpuEnable(void)
{
    if (Mm_MpuHalEnable() != 0) {
        return -1;
    }
    Mm_MpuEnabledFlag = 1;
    return 0;
}

int32_t Mm_MpuDisable(void)
{
    if (Mm_MpuHalDisable() != 0) {
        return -1;
    }
    Mm_MpuEnabledFlag = 0;
    return 0;
}

int Mm_MpuIsEnabled(void)
{
    return Mm_MpuEnabledFlag;
}

int32_t Mm_MpuSwitchApp(uint8_t appId)
{
    uint8_t index;
    uintptr_t base;
    uint32_t size;
    uint32_t attributes;
    int32_t ret;

    for (index = 0U; index < MM_MPU_MAX_REGIONS; ++index) {
        ret = Mm_MpuHalGetAppRegion(appId, index, &base, &size, &attributes);
        if (ret != 0) {
            if (index == 0U) {
                return -1;
            }
            break;
        }
        ret = Mm_MpuSetRegion(index, base, size, attributes);
        if (ret != 0) {
            return ret;
        }
    }
    return 0;
}

const Mm_MpuRegionType *Mm_MpuGetRegion(uint8_t index)
{
    if (index >= MM_MPU_MAX_REGIONS) {
        return NULL;
    }
    return &Mm_MpuRegions[index];
}
