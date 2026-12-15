/**
 * @file    ee_cortex_m_mc_hal_internal.c
 * @brief   Cortex-M multicore signal/spinlock HAL weak defaults.
 */

#include "ee_internal.h"
#include "ee_cortex_m_spinlock_hal.h"

#if defined(__GNUC__)
#define OSEE_MC_HAL_WEAK __attribute__((weak))
#else
#define OSEE_MC_HAL_WEAK
#endif

#if (!defined(OSEE_SINGLECORE))
OSEE_MC_HAL_WEAK void osEE_hal_signal_broadcast(void)
{
}

OSEE_MC_HAL_WEAK void osEE_hal_signal_core(CoreIdType core_id)
{
    (void)core_id;
}

OSEE_MC_HAL_WEAK void osEE_hal_signal_core_shutdown_os(CoreIdType core_id)
{
    (void)core_id;
}

OSEE_MC_HAL_WEAK void osEE_hal_signal_core_terminate_app(CoreIdType core_id)
{
    (void)core_id;
}

OSEE_MC_HAL_WEAK void osEE_hal_signal_core_rpc(CoreIdType core_id)
{
    (void)core_id;
}

OSEE_MC_HAL_WEAK OsEE_bool osEE_hal_start_core(CoreIdType core_id)
{
    (void)core_id;
    return OSEE_FALSE;
}

OSEE_MC_HAL_WEAK void osEE_hal_spin_init_lock(OsEE_spin_lock *p_lock)
{
    if (p_lock != NULL) {
        *p_lock = 0U;
    }
}

OSEE_MC_HAL_WEAK OsEE_bool osEE_hal_try_spin_lock(OsEE_spin_lock *p_lock)
{
    return osEE_cortex_m_spin_try_lock((volatile uint32_t *)p_lock);
}

OSEE_MC_HAL_WEAK OsEE_bool osEE_hal_spin_try_lock(OsEE_spin_lock *p_lock)
{
    return osEE_hal_try_spin_lock(p_lock);
}

OSEE_MC_HAL_WEAK void osEE_hal_spin_lock(OsEE_spin_lock *p_lock)
{
    osEE_cortex_m_spin_lock((volatile uint32_t *)p_lock);
}

OSEE_MC_HAL_WEAK void osEE_hal_spin_unlock(OsEE_spin_lock *p_lock)
{
    osEE_cortex_m_spin_unlock((volatile uint32_t *)p_lock);
}

OSEE_MC_HAL_WEAK TaskType osEE_hal_spin_get_owner(OsEE_spin_lock *p_lock)
{
    if (p_lock == NULL) {
        return INVALID_TASK;
    }
    if (*p_lock == 0U) {
        return INVALID_TASK;
    }
    return (TaskType)(*p_lock);
}
#endif /* !OSEE_SINGLECORE */
