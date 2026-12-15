/**
 * @file    ee_cortex_m_spinlock_hal.h
 * @brief   Cortex-M LDREX/STREX spinlock HAL helpers.
 */

#ifndef OSEE_CORTEX_M_SPINLOCK_HAL_H
#define OSEE_CORTEX_M_SPINLOCK_HAL_H

#include "ee_platform_types.h"

#if defined(__GNUC__)
#define OSEE_CORTEX_M_SPIN_BARRIER() __asm__ volatile ("dmb" ::: "memory")
#else
#define OSEE_CORTEX_M_SPIN_BARRIER() do { } while (0)
#endif

OSEE_STATIC_INLINE OsEE_bool
osEE_cortex_m_spin_try_lock(volatile uint32_t *p_lock)
{
#if defined(__arm__) || defined(__thumb__)
    OsEE_reg value = 1U;
    OsEE_reg status = 1U;

    __asm__ volatile (
        "ldrex %0, [%2]\n\t"
        "cmp %0, #0\n\t"
        "strexeq %1, %3, [%2]"
        : "=&r" (value), "=&r" (status)
        : "r" (p_lock), "r" (1U)
        : "cc", "memory");
    return (status == 0U) ? OSEE_TRUE : OSEE_FALSE;
#else
    uint32_t expected = 0U;
    return __atomic_compare_exchange_n(p_lock, &expected, 1U, 0,
                                       __ATOMIC_ACQUIRE,
                                       __ATOMIC_RELAXED)
               ? OSEE_TRUE
               : OSEE_FALSE;
#endif
}

OSEE_STATIC_INLINE void
osEE_cortex_m_spin_lock(volatile uint32_t *p_lock)
{
    while (osEE_cortex_m_spin_try_lock(p_lock) == OSEE_FALSE) {
        /* Spin until the lock is acquired. */
    }
}

OSEE_STATIC_INLINE void
osEE_cortex_m_spin_unlock(volatile uint32_t *p_lock)
{
    OSEE_CORTEX_M_SPIN_BARRIER();
#if defined(__arm__) || defined(__thumb__)
    {
        OsEE_reg status;
        __asm__ volatile (
            "strex %0, %1, [%2]"
            : "=&r" (status)
            : "r" (0U), "r" (p_lock)
            : "memory");
        (void)status;
    }
#else
    __atomic_store_n(p_lock, 0U, __ATOMIC_RELEASE);
#endif
    OSEE_CORTEX_M_SPIN_BARRIER();
}

OSEE_STATIC_INLINE OsEE_bool
osEE_cortex_m_spin_is_locked(volatile uint32_t *p_lock)
{
    return (*p_lock != 0U) ? OSEE_TRUE : OSEE_FALSE;
}

OSEE_STATIC_INLINE OsEE_bool
osEE_cortex_m_spin_get_owner(volatile uint32_t *p_lock)
{
    return (*p_lock != 0U) ? OSEE_TRUE : OSEE_FALSE;
}

#endif /* OSEE_CORTEX_M_SPINLOCK_HAL_H */
