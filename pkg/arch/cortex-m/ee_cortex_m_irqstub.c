/**
 * @file    ee_cortex_m_irqstub.c
 * @brief   Cortex-M ISR1/ISR2 entry stubs and common dispatch glue.
 */

#include "ee_internal.h"
#include "ee_cortex_m_irq_asm.h"

#if (defined(OSEE_HAS_DFX))
#include "ee_std_dfx.h"
#endif /* OSEE_HAS_DFX */
#if (defined(OSEE_HAS_ARTI))
#include "ee_oo_trace.h"
#endif /* OSEE_HAS_ARTI */

void osEE_cortex_m_isr1_stub(OsEE_isr_src_id source_id)
{
    osEE_cortex_m_irqstub(source_id);
}

void osEE_cortex_m_isr2_stub(TaskType tid)
{
    if (tid != INVALID_TASK) {
        (void)osEE_activate_isr2(tid);
    }
}

void osEE_cortex_m_irqstub(OsEE_isr_src_id source_id)
{
    osEE_cortex_m_dispatch_isr(source_id);
}

void osEE_cortex_m_default_handler(void)
{
    osEE_cortex_m_default_exception();
}

void osEE_cortex_m_hardfault_handler(void)
{
#if (defined(OSEE_HAS_STACK_MONITORING))
    (void)osEE_stack_check_context(OSEE_STACK_CONTEXT_EXCEPTION,
                                   (const OsEE_stack *)osEE_get_SP());
#endif /* OSEE_HAS_STACK_MONITORING */
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK))
    uint32_t cause = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_CFSR);
    (void)osEE_ar_call_protection_error(E_OS_PROTECTION_EXCEPTION,
                                        cause, 0U);
#elif (defined(OSEE_HAS_DFX))
    uint32_t cause = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_CFSR);
    Dfx_SaveErrorSnapshot((uint32_t)E_OS_PROTECTION_EXCEPTION, cause);
#endif
    osEE_cortex_m_default_exception();
}

static void osEE_cortex_m_fault_handler(StatusType error, uint32_t cause)
{
#if (defined(OSEE_HAS_STACK_MONITORING))
    (void)osEE_stack_check_context(OSEE_STACK_CONTEXT_EXCEPTION,
                                   (const OsEE_stack *)osEE_get_SP());
#endif /* OSEE_HAS_STACK_MONITORING */
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK))
    (void)osEE_ar_call_protection_error(error, cause, 0U);
#elif (defined(OSEE_HAS_DFX))
    Dfx_SaveErrorSnapshot((uint32_t)error, cause);
#else
    (void)error;
    (void)cause;
#endif
    osEE_cortex_m_default_exception();
}

void MemManage_Handler(void)
{
    uint32_t const cfsr = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_CFSR);
    StatusType error = E_OS_PROTECTION_MEMORY;

    if ((cfsr & 0x00000001UL) != 0UL) {
        error = E_OS_PROTECTION_EXECUTE;
    }
    osEE_cortex_m_fault_handler(error, cfsr);
}

void BusFault_Handler(void)
{
    uint32_t const cfsr = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_CFSR);

    osEE_cortex_m_fault_handler(E_OS_PROTECTION_MEMORY, cfsr);
}

void UsageFault_Handler(void)
{
    uint32_t const cfsr = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_CFSR);

    osEE_cortex_m_fault_handler(E_OS_PROTECTION_EXCEPTION, cfsr);
}

void osEE_cortex_m_pendsv_handler(void)
{
    /* PendSV is the Cortex-M deferred reschedule point. */
    osEE_cortex_m_exception_clear_pending((OsEE_reg)14U);
}

void osEE_cortex_m_systick_isr(void)
{
#if (defined(OSEE_HAS_TIMING_PROTECTION))
    osEE_tp_isr_enter(15U);
#endif /* OSEE_HAS_TIMING_PROTECTION */
#if (defined(OSEE_HAS_ARTI))
    osEE_arti_record_event(ARTI_EVENT_ISR_ENTER, 15U, 0U, 0U);
#endif /* OSEE_HAS_ARTI */
    osEE_cortex_m_system_timer_handler();
#if (defined(OSEE_HAS_STACK_MONITORING))
    (void)osEE_stack_check_context(OSEE_STACK_CONTEXT_SYSTEM,
                                   (const OsEE_stack *)osEE_get_SP());
#endif /* OSEE_HAS_STACK_MONITORING */
#if (defined(OSEE_HAS_TIMING_PROTECTION))
    osEE_tp_tick();
    osEE_tp_isr_exit(15U);
#endif /* OSEE_HAS_TIMING_PROTECTION */
#if (defined(OSEE_HAS_ARTI))
    osEE_arti_record_event(ARTI_EVENT_ISR_EXIT, 15U, 0U, 0U);
#endif /* OSEE_HAS_ARTI */
}

void osEE_cortex_m_isr_common_entry(OsEE_isr_src_id source_id)
{
    osEE_cortex_m_irqstub(source_id);
}
