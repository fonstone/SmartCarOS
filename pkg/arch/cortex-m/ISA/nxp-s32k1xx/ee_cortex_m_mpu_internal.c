/**
 * @file    ee_cortex_m_mpu_internal.c
 * @brief   NXP S32K1xx MPU integration.
 */

#include "ee_platform_types.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K1XX) || defined(OSEE_ARCH_CORTEX_M)
#include "ee_cortex_m_mpu_internal.h"
#include "ee_hal.h"

#if defined(__GNUC__)
#define OSEE_S32K1XX_MPU_WEAK __attribute__((weak))
#else
#define OSEE_S32K1XX_MPU_WEAK
#endif

OSEE_S32K1XX_MPU_WEAK void osEE_cortex_m_s32k1xx_mpu_init(void)
{
    /* S32K1xx exposes the ARMv7-M PMSAv7 MPU (8 regions on S32K14x). */
    OSEE_CORTEX_M_REG32(0xE000ED94UL) = 0UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

OSEE_S32K1XX_MPU_WEAK OsEE_bool
osEE_cortex_m_s32k1xx_mpu_set_region(uint8_t region, uintptr_t base,
                                     uint32_t size, uint32_t attr)
{
    uint32_t size_field = 0U;
    uint32_t value = size;
    uint32_t rasr;

    if ((region >= OSEE_S32K1XX_MPU_REGION_NUM) || (size == 0U) ||
        ((base & (uintptr_t)(size - 1U)) != 0U)) {
        return OSEE_FALSE;
    }
    while ((value > 1U) && (size_field < 31U)) {
        value >>= 1U;
        ++size_field;
    }
    rasr = (size_field - 1U) << 1U;
    rasr |= 1UL;
    if ((attr & 0x01UL) != 0U) {
        rasr |= (1UL << 28U);
    }
    if ((attr & 0x02UL) != 0U) {
        rasr |= (3UL << 24U);
    } else {
        rasr |= (1UL << 24U);
    }
    OSEE_CORTEX_M_REG32(0xE000ED98UL) = (uint32_t)region;
    OSEE_CORTEX_M_REG32(0xE000ED9CUL) = (uint32_t)base;
    OSEE_CORTEX_M_REG32(0xE000EDA0UL) = rasr;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
    return OSEE_TRUE;
}

OSEE_S32K1XX_MPU_WEAK void osEE_cortex_m_mpu_init(void)
{
    osEE_cortex_m_s32k1xx_mpu_init();
}

OSEE_S32K1XX_MPU_WEAK void osEE_cortex_m_s32k1xx_mpu_enable(void)
{
    OSEE_CORTEX_M_REG32(0xE000ED94UL) = 0x5UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

OSEE_S32K1XX_MPU_WEAK void osEE_cortex_m_s32k1xx_mpu_disable(void)
{
    OSEE_CORTEX_M_REG32(0xE000ED94UL) = 0UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

OSEE_S32K1XX_MPU_WEAK void osEE_cortex_m_mpu_enable(void)
{
    osEE_cortex_m_s32k1xx_mpu_enable();
}

OSEE_S32K1XX_MPU_WEAK void osEE_cortex_m_mpu_disable(void)
{
    osEE_cortex_m_s32k1xx_mpu_disable();
}

OSEE_S32K1XX_MPU_WEAK OsEE_bool osEE_cortex_m_mpu_switch_app(uint8_t app_id,
                                                             OsEE_bool enable)
{
    (void)app_id;
    if (enable == OSEE_TRUE) {
        osEE_cortex_m_mpu_enable();
    } else {
        osEE_cortex_m_mpu_disable();
    }
    return OSEE_TRUE;
}

OSEE_S32K1XX_MPU_WEAK OsEE_bool osEE_cortex_m_mpu_set_region(uint8_t region,
                                                             uintptr_t base,
                                                             uint32_t size,
                                                             uint32_t attr)
{
    return osEE_cortex_m_s32k1xx_mpu_set_region(region, base, size, attr);
}
#else
#error Unsupported SOC!
#endif
