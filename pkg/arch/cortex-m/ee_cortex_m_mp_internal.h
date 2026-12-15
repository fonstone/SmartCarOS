/**
 * @file    ee_cortex_m_mp_internal.h
 * @brief   Cortex-M memory-protection HAL interface.
 */

#ifndef OSEE_CORTEX_M_MP_INTERNAL_H
#define OSEE_CORTEX_M_MP_INTERNAL_H

#include "ee_platform_types.h"
#include "ee_kernel_types.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
#include "ee_oo_protection.h"
#endif

#define OSEE_CORTEX_M_CONTROL_NPRIV_BIT 0x00000001UL
#define OSEE_CORTEX_M_CONTROL_SPSEL_BIT 0x00000002UL

void osEE_cortex_m_mpu_init(void);
void osEE_cortex_m_mpu_enable(void);
void osEE_cortex_m_mpu_disable(void);
OsEE_bool osEE_cortex_m_mpu_set_region(uint8_t region, uintptr_t base,
                                       uint32_t size, uint32_t attr);
OsEE_bool osEE_cortex_m_mpu_switch_app(uint8_t app_id, OsEE_bool enable);

/* User-mode MPU configuration: CONTROL.nPRIV + PSP stack selection. */
void osEE_cortex_m_mpu_set_psp(OsEE_stack *p_psp);
void osEE_cortex_m_mpu_enter_user_mode(void);
void osEE_cortex_m_mpu_leave_user_mode(void);

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
void osEE_hal_mp_setup_ranges(OsEE_CDB *p_cdb, OsEE_TDB *p_tdb);
void osEE_hal_mp_setup_app_ranges(ApplicationType app_id, OsEE_bool enable);
void osEE_hal_mp_run_task_func(P2FUNC(void, TYPEDEF, f)(void));
void osEE_hal_mp_cb_in_osapp_ctx(OsEE_void_cb p_cb);
#endif
void osEE_hal_mp_enable_protections(OsEE_bool enable);

#endif /* OSEE_CORTEX_M_MP_INTERNAL_H */
