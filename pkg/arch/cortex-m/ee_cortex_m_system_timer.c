/**
 * @file    ee_cortex_m_system_timer.c
 * @brief   Cortex-M SysTick system timer and STM lost-tick recovery.
 */

#include "ee_internal.h"
#include "ee_cortex_m_systick.h"

#ifndef SYSTEM_CLOCK_FRQ
#define SYSTEM_CLOCK_FRQ OSEE_CORTEX_M_SYSTEM_CLOCK_HZ
#endif

static OsEE_CortexMSystickState osEE_cortex_m_systick_state;

static uint32_t osEE_cortex_m_system_timer_period(OsEE_CounterDB *p_counter_db)
{
    uint32_t period;

    if ((p_counter_db != NULL) &&
        (p_counter_db->nanosecond_per_tick != 0U)) {
        period = (uint32_t)OSEE_NANO_TO_TICKS(
            (uint64_t)p_counter_db->nanosecond_per_tick,
            (uint64_t)SYSTEM_CLOCK_FRQ);
#if (defined(OSTICKDURATION))
    } else {
        period = (uint32_t)OSEE_NANO_TO_TICKS((uint64_t)OSTICKDURATION,
                                               (uint64_t)SYSTEM_CLOCK_FRQ);
#else
    } else {
        period = (uint32_t)(SYSTEM_CLOCK_FRQ / 1000UL);
#endif
    }
    if (period == 0U) {
        period = 1U;
    }
    return period;
}

void osEE_cortex_m_systick_init_state(OsEE_CortexMSystickState *p_state,
                                      uint32_t period)
{
    if (p_state == NULL) {
        return;
    }
    p_state->period = period;
    p_state->accumulated = 0U;
    p_state->lost_ticks = 0U;
    p_state->running = 0U;
}

static void osEE_cortex_m_system_timer_init_counter(OsEE_CounterDB *p_counter_db)
{
    uint32_t const period = osEE_cortex_m_system_timer_period(p_counter_db);

    if (p_counter_db != NULL) {
        if (p_counter_db->p_counter_cb != NULL) {
            p_counter_db->p_counter_cb->cnt_per_tick = period;
        }
    }

    osEE_cortex_m_systick_init_state(&osEE_cortex_m_systick_state, period);
    osEE_cortex_m_systick_set_period((OsEE_reg)period);
    osEE_cortex_m_systick_enable_int();
    osEE_cortex_m_systick_start();
    osEE_cortex_m_systick_state.running = 1U;
}

void osEE_cortex_m_system_timer_init(void)
{
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    OsEE_CounterDB *p_counter_db = NULL;

#if (defined(OSEE_HAS_COUNTERS))
    if ((p_cdb != NULL) && (p_cdb->p_sys_counter_db != NULL)) {
        p_counter_db = (OsEE_CounterDB *)p_cdb->p_sys_counter_db;
    }
#endif
    osEE_cortex_m_system_timer_init_counter(p_counter_db);
}

void osEE_hal_initialize_system_timer(OsEE_CounterDB *p_counter_db)
{
    osEE_cortex_m_system_timer_init_counter(p_counter_db);
}

void osEE_hal_stop_system_timer(void)
{
    osEE_cortex_m_systick_stop();
    osEE_cortex_m_systick_disable_int();
    osEE_cortex_m_systick_state.running = 0U;
}

void osEE_hal_start_hardware_counter(void)
{
    osEE_cortex_m_systick_start();
    osEE_cortex_m_systick_state.running = 1U;
}

void osEE_hal_stop_hardware_counter(void)
{
    osEE_cortex_m_systick_stop();
    osEE_cortex_m_systick_state.running = 0U;
}

ISR2(osEE_cortex_m_system_timer_handler)
{
    OsEE_reg const flags = osEE_hal_begin_nested_primitive();
#if (defined(OSEE_HAS_COUNTERS))
    OsEE_CDB *p_cdb = osEE_get_curr_core();

    if ((p_cdb != NULL) && (p_cdb->p_sys_counter_db != NULL)) {
        osEE_counter_increment(p_cdb->p_sys_counter_db);
    }
#endif
    osEE_hal_end_nested_primitive(flags);
}

#if (defined(OSEE_CORTEX_M_STM_LOST_TICK_RECOVERY))
typedef int32_t OsEE_cortex_m_stm_delta_t;

extern uint32_t osEE_cortex_m_st_get_cnt(uint8_t st_dev);
extern void osEE_cortex_m_st_set_timeout(uint8_t st_dev, uint32_t timeout);

/* STM generic timer handler with lost-tick recovery. */
void osEE_cortex_m_stm_system_timer_handler(uint32_t curr,
                                            uint32_t timeout,
                                            uint32_t delta)
{
    OsEE_reg flags = osEE_hal_begin_nested_primitive();
    OsEE_CDB *p_cdb = osEE_get_curr_core();

    do {
        osEE_cortex_m_exception_clear_pending((OsEE_reg)15U);
        if ((p_cdb != NULL) && (p_cdb->p_sys_counter_db != NULL)) {
            osEE_counter_increment(p_cdb->p_sys_counter_db);
        }
        curr = osEE_cortex_m_st_get_cnt(0U);
        while (((OsEE_cortex_m_stm_delta_t)(curr - timeout)) >
               (OsEE_cortex_m_stm_delta_t)delta) {
            if ((p_cdb != NULL) && (p_cdb->p_sys_counter_db != NULL)) {
                osEE_counter_increment(p_cdb->p_sys_counter_db);
            }
            ++osEE_cortex_m_systick_state.lost_ticks;
            timeout += delta;
        }
        osEE_cortex_m_st_set_timeout(0U, timeout);
    } while (((OsEE_cortex_m_stm_delta_t)(curr - timeout)) >= 0);

    osEE_hal_end_nested_primitive(flags);
}
#endif /* OSEE_CORTEX_M_STM_LOST_TICK_RECOVERY */
