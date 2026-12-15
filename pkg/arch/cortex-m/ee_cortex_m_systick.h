/**
 * @file    ee_cortex_m_systick.h
 * @brief   Cortex-M SysTick timer register API and lost-tick helpers.
 */

#ifndef OSEE_CORTEX_M_SYSTICK_H
#define OSEE_CORTEX_M_SYSTICK_H

#include "ee_platform_types.h"
#include "ee_hal.h"
#include "ee_cortex_m_irq.h"

#define OSEE_CORTEX_M_SYSTICK_CSR       (OSEE_CORTEX_M_SYSTICK_BASE + 0x00UL)
#define OSEE_CORTEX_M_SYSTICK_RVR       (OSEE_CORTEX_M_SYSTICK_BASE + 0x04UL)
#define OSEE_CORTEX_M_SYSTICK_CVR       (OSEE_CORTEX_M_SYSTICK_BASE + 0x08UL)
#define OSEE_CORTEX_M_SYSTICK_CALIB     (OSEE_CORTEX_M_SYSTICK_BASE + 0x0CUL)

#define OSEE_CORTEX_M_SYSTICK_ENABLE    (1UL << 0U)
#define OSEE_CORTEX_M_SYSTICK_TICKINT   (1UL << 1U)
#define OSEE_CORTEX_M_SYSTICK_CLKSOURCE (1UL << 2U)
#define OSEE_CORTEX_M_SYSTICK_COUNTFLAG (1UL << 16U)

typedef struct OsEE_CortexMSystickState_tag {
    uint32_t period;
    uint32_t accumulated;
    uint32_t lost_ticks;
    uint8_t  running;
} OsEE_CortexMSystickState;

OSEE_STATIC_INLINE void osEE_cortex_m_systick_set_period(OsEE_reg period)
{
    if (period == 0U) {
        period = 1U;
    }
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_RVR) = (uint32_t)(period - 1U);
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_CVR) = 0U;
}

OSEE_STATIC_INLINE OsEE_reg osEE_cortex_m_systick_get_period(void)
{
    return (OsEE_reg)(OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_RVR) + 1U);
}

OSEE_STATIC_INLINE void osEE_cortex_m_systick_enable_int(void)
{
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_CSR) |= OSEE_CORTEX_M_SYSTICK_TICKINT;
}

OSEE_STATIC_INLINE void osEE_cortex_m_systick_disable_int(void)
{
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_CSR) &= ~OSEE_CORTEX_M_SYSTICK_TICKINT;
}

OSEE_STATIC_INLINE void osEE_cortex_m_systick_enable(void)
{
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_CSR) |= OSEE_CORTEX_M_SYSTICK_ENABLE;
}

OSEE_STATIC_INLINE void osEE_cortex_m_systick_disable(void)
{
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_CSR) &= ~OSEE_CORTEX_M_SYSTICK_ENABLE;
}

OSEE_STATIC_INLINE void osEE_cortex_m_systick_start(void)
{
    osEE_cortex_m_systick_enable();
}

OSEE_STATIC_INLINE void osEE_cortex_m_systick_stop(void)
{
    osEE_cortex_m_systick_disable();
}

OSEE_STATIC_INLINE uint32_t osEE_cortex_m_systick_get_current(void)
{
    return OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_CVR);
}

OSEE_STATIC_INLINE uint32_t osEE_cortex_m_systick_take_countflag(void)
{
    uint32_t const csr = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_CSR);

    return csr & OSEE_CORTEX_M_SYSTICK_COUNTFLAG;
}

OSEE_STATIC_INLINE void osEE_cortex_m_systick_set_clock_source(uint8_t use_core)
{
    if (use_core != 0U) {
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_CSR) |=
            OSEE_CORTEX_M_SYSTICK_CLKSOURCE;
    } else {
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SYSTICK_CSR) &=
            ~OSEE_CORTEX_M_SYSTICK_CLKSOURCE;
    }
}

void osEE_cortex_m_systick_init_state(OsEE_CortexMSystickState *p_state,
                                      uint32_t period);

#endif /* OSEE_CORTEX_M_SYSTICK_H */
