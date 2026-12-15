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

OSEE_MP_WEAK void osEE_cortex_m_mpu_init(void)
{
}

OSEE_MP_WEAK void osEE_cortex_m_mpu_enable(void)
{
}

OSEE_MP_WEAK void osEE_cortex_m_mpu_disable(void)
{
}

OSEE_MP_WEAK OsEE_bool osEE_cortex_m_mpu_set_region(uint8_t region,
                                                    uintptr_t base,
                                                    uint32_t size,
                                                    uint32_t attr)
{
    (void)region;
    (void)base;
    (void)size;
    (void)attr;
    return OSEE_FALSE;
}

OSEE_MP_WEAK OsEE_bool osEE_cortex_m_mpu_switch_app(uint8_t app_id,
                                                    OsEE_bool enable)
{
    (void)app_id;
    (void)enable;
    return OSEE_TRUE;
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
