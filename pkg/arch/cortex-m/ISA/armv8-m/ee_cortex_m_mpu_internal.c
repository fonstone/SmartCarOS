/**
 * @file    ee_cortex_m_mpu_internal.c
 * @brief   ARMv8-M PMSAv8 MPU driver.
 */

#include "ee_cortex_m_mpu_internal.h"
#include "ee_hal.h"

void osEE_cortex_m_mpu_v8_init(void)
{
    OSEE_CORTEX_M_REG32(OSEE_MPU_V8_CTRL) = 0UL;
    OSEE_CORTEX_M_REG32(OSEE_MPU_V8_MAIR0) = 0x00000000UL;
    OSEE_CORTEX_M_REG32(OSEE_MPU_V8_MAIR1) = 0x00000000UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

void osEE_cortex_m_mpu_v8_enable(void)
{
    OSEE_CORTEX_M_REG32(OSEE_MPU_V8_CTRL) = 0x00000005UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

void osEE_cortex_m_mpu_v8_disable(void)
{
    OSEE_CORTEX_M_REG32(OSEE_MPU_V8_CTRL) = 0UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

OsEE_bool osEE_cortex_m_mpu_v8_set_region(uint8_t region, uintptr_t base,
                                          uint32_t size, uint32_t attr)
{
    uint32_t rbar;
    uint32_t rlar;

    if ((size == 0U) || ((base & (uintptr_t)(size - 1U)) != 0U)) {
        return OSEE_FALSE;
    }
    rbar = (uint32_t)(base & ~0x1FUL) | 0x00000004UL;
    rlar = (uint32_t)((base + size - 1U) & ~0x1FUL) | 0x00000001UL;
    if ((attr & 0x01UL) != 0U) {
        rlar |= (1UL << 2U); /* XN */
    }
    if ((attr & 0x02UL) != 0U) {
        rlar |= (3UL << 1U); /* AP */
    }
    OSEE_CORTEX_M_REG32(OSEE_MPU_V8_RNR) = (uint32_t)region;
    OSEE_CORTEX_M_REG32(OSEE_MPU_V8_RBAR) = rbar;
    OSEE_CORTEX_M_REG32(OSEE_MPU_V8_RLAR) = rlar;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
    return OSEE_TRUE;
}
