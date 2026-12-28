/**
 * @file    ee_cortex_m_mc_hal_internal.c
 * @brief   Cortex-M multicore signal/spinlock HAL weak defaults.
 */

#include "ee_internal.h"

#if defined(__GNUC__)
#define OSEE_MC_HAL_WEAK __attribute__((weak))
#else
#define OSEE_MC_HAL_WEAK
#endif

#if (!defined(OSEE_SINGLECORE))
#define OSEE_CORTEX_M_SPIN_OWNER_MASK    0xFF000000UL
#define OSEE_CORTEX_M_SPIN_DEPTH_MASK    0x00FFFFFFUL
#define OSEE_CORTEX_M_SPIN_OWNER_SHIFT   24U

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

static uint32_t osEE_cortex_m_spin_owner_tag(CoreIdType core_id)
{
    return (((uint32_t)core_id + 1UL) << OSEE_CORTEX_M_SPIN_OWNER_SHIFT);
}

OSEE_MC_HAL_WEAK void osEE_hal_spin_init_lock(OsEE_spin_lock *p_lock)
{
    if (p_lock != NULL) {
        __atomic_store_n(p_lock, 0U, __ATOMIC_RELEASE);
    }
}

OSEE_MC_HAL_WEAK OsEE_bool osEE_hal_spin_try_lock(OsEE_spin_lock *p_lock)
{
    uint32_t expected;
    uint32_t owner;
    CoreIdType const core_id = osEE_get_curr_core_id();

    if (p_lock == NULL) {
        return OSEE_FALSE;
    }
    owner = osEE_cortex_m_spin_owner_tag(core_id);
    expected = __atomic_load_n(p_lock, __ATOMIC_ACQUIRE);
    if ((expected & OSEE_CORTEX_M_SPIN_OWNER_MASK) == owner) {
        uint32_t depth = expected & OSEE_CORTEX_M_SPIN_DEPTH_MASK;
        if (depth < OSEE_CORTEX_M_SPIN_DEPTH_MASK) {
            uint32_t next = owner | (depth + 1U);
            return (__atomic_compare_exchange_n(p_lock, &expected, next, 0,
                    __ATOMIC_ACQUIRE, __ATOMIC_RELAXED) != 0)
                       ? OSEE_TRUE : OSEE_FALSE;
        }
        return OSEE_FALSE;
    }
    expected = 0U;
    if (__atomic_compare_exchange_n(p_lock, &expected, owner | 1U, 0,
            __ATOMIC_ACQUIRE, __ATOMIC_RELAXED) != 0) {
        return OSEE_TRUE;
    }
    return OSEE_FALSE;
}

OSEE_MC_HAL_WEAK OsEE_bool osEE_hal_try_spin_lock(OsEE_spin_lock *p_lock)
{
    return osEE_hal_spin_try_lock(p_lock);
}

OSEE_MC_HAL_WEAK void osEE_hal_spin_lock(OsEE_spin_lock *p_lock)
{
    while (osEE_hal_spin_try_lock(p_lock) == OSEE_FALSE) {
        __asm__ volatile ("nop");
    }
}

OSEE_MC_HAL_WEAK void osEE_hal_spin_unlock(OsEE_spin_lock *p_lock)
{
    uint32_t value;
    uint32_t owner;
    CoreIdType const core_id = osEE_get_curr_core_id();

    if (p_lock == NULL) {
        return;
    }
    owner = osEE_cortex_m_spin_owner_tag(core_id);
    value = __atomic_load_n(p_lock, __ATOMIC_ACQUIRE);
    if ((value & OSEE_CORTEX_M_SPIN_OWNER_MASK) != owner) {
        return;
    }
    while (value != 0U) {
        uint32_t depth = value & OSEE_CORTEX_M_SPIN_DEPTH_MASK;
        uint32_t next = (depth > 1U) ? (owner | (depth - 1U)) : 0U;
        if (__atomic_compare_exchange_n(p_lock, &value, next, 0,
                __ATOMIC_RELEASE, __ATOMIC_RELAXED) != 0) {
            break;
        }
    }
}

OSEE_MC_HAL_WEAK CoreIdType osEE_hal_spin_get_owner(OsEE_spin_lock *p_lock)
{
    uint32_t value;

    if (p_lock == NULL) {
        return OSEE_CORE_ID_INVALID;
    }
    value = __atomic_load_n(p_lock, __ATOMIC_ACQUIRE);
    if ((value & OSEE_CORTEX_M_SPIN_OWNER_MASK) == 0U) {
        return OSEE_CORE_ID_INVALID;
    }
    return (CoreIdType)(((value >> OSEE_CORTEX_M_SPIN_OWNER_SHIFT) & 0xFFU) -
                        1U);
}
#endif /* !OSEE_SINGLECORE */
