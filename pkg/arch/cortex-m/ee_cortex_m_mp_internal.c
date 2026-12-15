/**
 * @file    ee_cortex_m_mp_internal.c
 * @brief   Cortex-M common MPU / OS-Application context HAL.
 */

#include "ee_internal.h"
#include "ee_cortex_m_mp_internal.h"

#if defined(__GNUC__)
#define OSEE_MP_WEAK __attribute__((weak))
#else
#define OSEE_MP_WEAK
#endif

#define OSEE_CORTEX_M_MPU_V7_CTRL       0xE000ED94UL
#define OSEE_CORTEX_M_MPU_V7_RNR        0xE000ED98UL
#define OSEE_CORTEX_M_MPU_V7_RBAR       0xE000ED9CU
#define OSEE_CORTEX_M_MPU_V7_RASR       0xE000EDA0UL

OSEE_MP_WEAK void osEE_cortex_m_mpu_init(void)
{
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_MPU_V7_CTRL) = 0UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

OSEE_MP_WEAK void osEE_cortex_m_mpu_enable(void)
{
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_MPU_V7_CTRL) = 0x5UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

OSEE_MP_WEAK void osEE_cortex_m_mpu_disable(void)
{
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_MPU_V7_CTRL) = 0UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

OSEE_MP_WEAK OsEE_bool osEE_cortex_m_mpu_set_region(uint8_t region,
                                                    uintptr_t base,
                                                    uint32_t size,
                                                    uint32_t attr)
{
    uint32_t value = size;
    uint32_t size_field = 0U;
    uint32_t rasr;

    if ((size == 0U) || ((base & (uintptr_t)(size - 1U)) != 0U)) {
        return OSEE_FALSE;
    }
    while ((value > 1U) && (size_field < 31U)) {
        value >>= 1U;
        ++size_field;
    }
    if (size_field < 4U) {
        size_field = 4U;
    }
    rasr = (1UL << 0U) | ((size_field - 1U) << 1U);
    if ((attr & 0x01UL) != 0U) {
        rasr |= (1UL << 28U);
    }
    if ((attr & 0x02UL) != 0U) {
        rasr |= (3UL << 24U);
    } else {
        rasr |= (1UL << 24U);
    }
    if ((attr & 0x04UL) == 0U) {
        rasr |= (1UL << 16U);
    } else {
        rasr |= (1UL << 17U) | (1UL << 18U);
    }
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_MPU_V7_RNR) = (uint32_t)region;
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_MPU_V7_RBAR) = (uint32_t)base;
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_MPU_V7_RASR) = rasr;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
    return OSEE_TRUE;
}

OSEE_MP_WEAK OsEE_bool osEE_cortex_m_mpu_switch_app(uint8_t app_id,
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

void osEE_cortex_m_mpu_set_psp(OsEE_stack *p_psp)
{
    OsEE_reg const value = (OsEE_reg)(uintptr_t)p_psp;

    __asm__ volatile ("msr psp, %0" :: "r"(value) : "memory");
    __asm__ volatile ("isb" ::: "memory");
}

void osEE_cortex_m_mpu_enter_user_mode(void)
{
    OsEE_reg control;

    __asm__ volatile ("mrs %0, control" : "=r"(control));
    control |= (OSEE_CORTEX_M_CONTROL_NPRIV_BIT |
                OSEE_CORTEX_M_CONTROL_SPSEL_BIT);
    __asm__ volatile ("msr control, %0" :: "r"(control) : "memory");
    __asm__ volatile ("isb" ::: "memory");
}

void osEE_cortex_m_mpu_leave_user_mode(void)
{
    OsEE_reg control;

    __asm__ volatile ("mrs %0, control" : "=r"(control));
    control &= ~OSEE_CORTEX_M_CONTROL_NPRIV_BIT;
    __asm__ volatile ("msr control, %0" :: "r"(control) : "memory");
    __asm__ volatile ("isb" ::: "memory");
}

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
OSEE_MP_WEAK void osEE_hal_mp_setup_ranges(OsEE_CDB *p_cdb, OsEE_TDB *p_tdb)
{
    (void)p_cdb;
    if ((p_tdb != NULL) && (p_tdb->hdb.p_scb != NULL) &&
        (p_tdb->hdb.p_sdb != NULL)) {
        OsEE_SDB *p_sdb = (OsEE_SDB *)p_tdb->hdb.p_sdb;
        if ((p_sdb->p_bos != NULL) && (p_sdb->stack_size != 0U)) {
            uintptr_t const base =
                (uintptr_t)p_sdb->p_bos - (uintptr_t)p_sdb->stack_size;
            (void)osEE_cortex_m_mpu_set_region(0U, base,
                                               (uint32_t)p_sdb->stack_size,
                                               0x01UL);
        }
    }
}

OSEE_MP_WEAK void osEE_hal_mp_setup_app_ranges(ApplicationType app_id,
                                               OsEE_bool enable)
{
    (void)osEE_cortex_m_mpu_switch_app((uint8_t)app_id, enable);
}

OSEE_MP_WEAK void osEE_hal_mp_run_task_func(P2FUNC(void, TYPEDEF, f)(void))
{
    if (f != NULL) {
        f();
    }
}

OSEE_MP_WEAK void osEE_hal_mp_cb_in_osapp_ctx(OsEE_void_cb p_cb)
{
    if (p_cb != NULL) {
        p_cb();
    }
}
#endif /* memory/service protection */

OSEE_MP_WEAK void osEE_hal_mp_enable_protections(OsEE_bool enable)
{
    if (enable == OSEE_TRUE) {
        osEE_cortex_m_mpu_enable();
    } else {
        osEE_cortex_m_mpu_disable();
    }
}
