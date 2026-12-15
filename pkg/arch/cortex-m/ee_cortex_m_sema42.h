/**
 * @file    ee_cortex_m_sema42.h
 * @brief   Cortex-M SEMA42 hardware semaphore helpers (NXP S32K3/S32G).
 */

#ifndef OSEE_CORTEX_M_SEMA42_H
#define OSEE_CORTEX_M_SEMA42_H

#include "ee_platform_types.h"
#include "ee_hal.h"

#ifndef OSEE_CORTEX_M_SEMA42_BASE
#define OSEE_CORTEX_M_SEMA42_BASE       0x40460000UL
#endif

#ifndef OSEE_CORTEX_M_SEMA42_GATE_COUNT
#define OSEE_CORTEX_M_SEMA42_GATE_COUNT 16U
#endif

#define OSEE_CORTEX_M_SEMA42_GATE(gate) \
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SEMA42_BASE + ((uint32_t)(gate) * 4UL))

OSEE_STATIC_INLINE OsEE_bool
osEE_cortex_m_sema42_try_lock(uint8_t gate)
{
    OsEE_reg guard;

    if (gate >= OSEE_CORTEX_M_SEMA42_GATE_COUNT) {
        return OSEE_FALSE;
    }
    guard = (OsEE_reg)((uint32_t)osEE_get_curr_core_id() + 1UL);
    if (OSEE_CORTEX_M_SEMA42_GATE(gate) == 0UL) {
        OSEE_CORTEX_M_SEMA42_GATE(gate) = (uint32_t)guard;
        __asm__ volatile ("dmb" ::: "memory");
        if (OSEE_CORTEX_M_SEMA42_GATE(gate) == (uint32_t)guard) {
            return OSEE_TRUE;
        }
    }
    return OSEE_FALSE;
}

OSEE_STATIC_INLINE void
osEE_cortex_m_sema42_lock(uint8_t gate)
{
    while (osEE_cortex_m_sema42_try_lock(gate) == OSEE_FALSE) {
        /* Lease spin until gate becomes free. */
    }
}

OSEE_STATIC_INLINE void
osEE_cortex_m_sema42_unlock(uint8_t gate)
{
    if (gate < OSEE_CORTEX_M_SEMA42_GATE_COUNT) {
        __asm__ volatile ("dmb" ::: "memory");
        OSEE_CORTEX_M_SEMA42_GATE(gate) = 0UL;
    }
}

OSEE_STATIC_INLINE uint8_t
osEE_cortex_m_sema42_get_owner(uint8_t gate)
{
    if (gate >= OSEE_CORTEX_M_SEMA42_GATE_COUNT) {
        return 0xFFU;
    }
    return (uint8_t)OSEE_CORTEX_M_SEMA42_GATE(gate);
}

OSEE_STATIC_INLINE void
osEE_cortex_m_sema42_reset_all(void)
{
    uint8_t i;

    for (i = 0U; i < OSEE_CORTEX_M_SEMA42_GATE_COUNT; ++i) {
        OSEE_CORTEX_M_SEMA42_GATE(i) = 0UL;
    }
}

#endif /* OSEE_CORTEX_M_SEMA42_H */
