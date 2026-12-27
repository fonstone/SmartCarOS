/**
 * @file    ee_cortex_m_cstart.c
 * @brief   Cortex-M C runtime startup, kernel data init and StartOS hooks.
 */

#include "ee_internal.h"
#include "ee_cortex_m_mp_internal.h"
#include "ee_std_stack_monitoring.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK)) || \
    (defined(OSEE_HAS_OS_APPLICATIONS)) || \
    (defined(OSEE_HAS_TRUSTED_FUNCTION)) || \
    (defined(OSEE_HAS_PERIPHERAL_PROTECTION))
#define OSEE_CORTEX_M_HAS_PROTECTION 1
#include "ee_oo_protection.h"
#endif

#if defined(__GNUC__)
#define OSEE_CORTEX_M_CSTART_WEAK __attribute__((weak))
#else
#define OSEE_CORTEX_M_CSTART_WEAK
#endif

#ifndef OSEE_CORTEX_M_SYSTEM_STACK_SIZE
#define OSEE_CORTEX_M_SYSTEM_STACK_SIZE 2048U
#endif

extern uint32_t __bss_start__[];
extern uint32_t __bss_end__[];
extern uint32_t __data_start__[];
extern uint32_t __data_end__[];
extern uint32_t __data_load_start__[];

void osEE_clear_bss_and_load_data(void)
{
    uint32_t *p_bss;
    uint32_t *p_data;
    uint32_t *p_load;

    p_bss = __bss_start__;
    while (p_bss < __bss_end__) {
        *p_bss = 0U;
        ++p_bss;
    }

    p_data = __data_start__;
    p_load = __data_load_start__;
    while (p_data < __data_end__) {
        *p_data = *p_load;
        ++p_data;
        ++p_load;
    }
}

void osEE_cortex_m_clear_bss_and_load_data(void)
{
    osEE_clear_bss_and_load_data();
}

FUNC(void, OS_CODE) osEE_hal_nop(void)
{
    __asm__ volatile ("nop");
}

FUNC(void, OS_CODE) osEE_hal_sleep(void)
{
    __asm__ volatile ("wfi");
}

FUNC(void, OS_CODE) osEE_cpu_shutdown(void)
{
    osEE_hal_disableIRQ();
    for (;;) {
        __asm__ volatile ("wfi");
    }
}

OSEE_CORTEX_M_CSTART_WEAK void osEE_cortex_m_soc_init(void)
{
    /* SoC ports override this with clock/power/watchdog setup. */
}

OSEE_CORTEX_M_CSTART_WEAK OsEE_core_id osEE_cortex_m_core_id(void)
{
    return (OsEE_core_id)0U;
}

OSEE_CORTEX_M_CSTART_WEAK void osEE_curr_task_time_pause(void)
{
}

OSEE_CORTEX_M_CSTART_WEAK void osEE_curr_task_time_resume(void)
{
}

OSEE_CORTEX_M_CSTART_WEAK void osEE_do_action_async(void)
{
}

OSEE_CORTEX_M_CSTART_WEAK void osEE_cortex_m_early_preemption_check(void)
{
}

OsEE_bool osEE_hal_stack_check_overflow(const OsEE_stack *p_tos,
                                        const OsEE_stack *p_bos,
                                        const OsEE_stack *sp)
{
    uint32_t i;

    if ((p_tos == NULL) || (p_bos == NULL) || (sp == NULL)) {
        return OSEE_TRUE;
    }
    if ((sp < p_tos) || (sp > p_bos)) {
        return OSEE_TRUE;
    }
    for (i = 0U; i < OSEE_STACK_CHECK_NUMBER; ++i) {
        if (p_tos[i] != (OsEE_stack)OSEE_FILL_PATTERN) {
            return OSEE_TRUE;
        }
    }
    return OSEE_FALSE;
}

void osEE_C_init(void)
{
    osEE_clear_bss_and_load_data();
    osEE_kernel_data_init();

#if (defined(OSEE_CORTEX_M_HAS_PROTECTION))
    osEE_protection_init();
#endif
#if (defined(OSEE_HAS_STACK_MONITORING))
    {
        OsEE_stack *p_bos = (OsEE_stack *)osee_core0_sys_stack_bottom;
        OsEE_stack *p_tos = (OsEE_stack *)(p_bos -
            (OSEE_CORTEX_M_SYSTEM_STACK_SIZE / sizeof(OsEE_stack)));
        osEE_stack_register_context(OSEE_STACK_CONTEXT_ISR, p_tos, p_bos);
        osEE_stack_register_context(OSEE_STACK_CONTEXT_EXCEPTION,
                                    p_tos, p_bos);
        osEE_stack_register_context(OSEE_STACK_CONTEXT_SYSTEM, p_tos, p_bos);
    }
#endif
    osEE_cortex_m_soc_init();
    osEE_cortex_m_int_init();
}

FUNC(OsEE_bool, OS_CODE) osEE_cpu_startos(void)
{
    OsEE_bool const ok = osEE_std_cpu_startos();

    if (ok == OSEE_TRUE) {
        osEE_cortex_m_int_init();
#if (defined(OSTICKDURATION)) || (defined(OSEE_HAS_SYSTEM_TIMER))
        osEE_cortex_m_system_timer_init();
#endif
    }
    return ok;
}
