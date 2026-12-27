/**
 * @file    ee_cortex_m_mpu_internal.c
 * @brief   ARMv7-M PMSAv7 MPU driver.
 */

#include "ee_cortex_m_mpu_internal.h"
#include "ee_hal.h"

static uint32_t osEE_cortex_m_mpu_v7_size_field(uint32_t size)
{
    uint32_t field = 0U;
    uint32_t value = size;

    while ((value > 1U) && (field < 31U)) {
        value >>= 1U;
        ++field;
    }
    return field;
}

void osEE_cortex_m_mpu_v7_init(void)
{
    uint32_t regions;
    uint32_t i;

    regions = (OSEE_CORTEX_M_REG32(OSEE_MPU_V7_TYPE) >> 8U) & 0xFFUL;
    if (regions == 0U) {
        return;
    }
    OSEE_CORTEX_M_REG32(OSEE_MPU_V7_CTRL) = 0UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
    for (i = 0U; i < regions; ++i) {
        OSEE_CORTEX_M_REG32(OSEE_MPU_V7_RNR) = i;
        OSEE_CORTEX_M_REG32(OSEE_MPU_V7_RBAR) = 0UL;
        OSEE_CORTEX_M_REG32(OSEE_MPU_V7_RASR) = 0UL;
    }
}

void osEE_cortex_m_mpu_v7_enable(void)
{
    uint32_t const ctrl = OSEE_MPU_V7_CTRL_ENABLE |
                          OSEE_MPU_V7_CTRL_PRIVDEFENA |
                          OSEE_MPU_V7_CTRL_HFNMIENA;

    OSEE_CORTEX_M_REG32(OSEE_MPU_V7_CTRL) = ctrl;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

void osEE_cortex_m_mpu_v7_disable(void)
{
    OSEE_CORTEX_M_REG32(OSEE_MPU_V7_CTRL) = 0UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

OsEE_bool osEE_cortex_m_mpu_v7_set_region(uint8_t region, uintptr_t base,
                                          uint32_t size, uint32_t attr)
{
    uint32_t rasr;
    uint32_t size_field;

    if ((size == 0U) || ((base & (uintptr_t)(size - 1U)) != 0U)) {
        return OSEE_FALSE;
    }
    size_field = osEE_cortex_m_mpu_v7_size_field(size);
    if (size_field < 4U) {
        size_field = 4U;
    }
    rasr = (1UL << 0U) | ((size_field - 1U) << 1U);
    if ((attr & 0x01UL) != 0U) {
        rasr |= (1UL << 28U); /* XN */
    }
    if ((attr & 0x02UL) != 0U) {
        rasr |= (3UL << 24U); /* AP=full access */
    } else {
        rasr |= (1UL << 24U); /* AP=privileged only */
    }
    if ((attr & 0x04UL) != 0U) {
        rasr |= (7UL << 16U); /* TEX=0,S=1,C=1,B=1 normal WB */
    } else {
        rasr |= (1UL << 16U); /* B=1,C=0,TEX=0 device memory */
    }
    OSEE_CORTEX_M_REG32(OSEE_MPU_V7_RNR) = (uint32_t)region;
    OSEE_CORTEX_M_REG32(OSEE_MPU_V7_RBAR) = (uint32_t)base;
    OSEE_CORTEX_M_REG32(OSEE_MPU_V7_RASR) = rasr;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
    return OSEE_TRUE;
}

uint32_t osEE_cortex_m_mpu_v7_get_type(void)
{
    return OSEE_CORTEX_M_REG32(OSEE_MPU_V7_TYPE);
}

/* Common kernel-facing MPU entry points (armv7-m implementation). */
void osEE_cortex_m_mpu_init(void)
{
    osEE_cortex_m_mpu_v7_init();
}

void osEE_cortex_m_mpu_enable(void)
{
    osEE_cortex_m_mpu_v7_enable();
}

void osEE_cortex_m_mpu_disable(void)
{
    osEE_cortex_m_mpu_v7_disable();
}

OsEE_bool osEE_cortex_m_mpu_set_region(uint8_t region, uintptr_t base,
                                       uint32_t size, uint32_t attr)
{
    return osEE_cortex_m_mpu_v7_set_region(region, base, size, attr);
}

OsEE_bool osEE_cortex_m_mpu_switch_app(uint8_t app_id, OsEE_bool enable)
{
    if (enable == OSEE_TRUE) {
        osEE_cortex_m_mpu_v7_enable();
    } else {
        osEE_cortex_m_mpu_v7_disable();
    }
    (void)app_id;
    return OSEE_TRUE;
}
