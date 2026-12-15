/**
 * @file    ee_cortex_m_irqstub.c
 * @brief   Cortex-M ISR1/ISR2 entry stubs and common dispatch glue.
 */

#include "ee_internal.h"
#include "ee_cortex_m_irq_asm.h"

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
    osEE_cortex_m_default_exception();
}

void osEE_cortex_m_pendsv_handler(void)
{
    /* PendSV is the Cortex-M deferred reschedule point. */
    osEE_cortex_m_exception_clear_pending((OsEE_reg)14U);
}

void osEE_cortex_m_systick_isr(void)
{
    osEE_cortex_m_system_timer_handler();
}

void osEE_cortex_m_isr_common_entry(OsEE_isr_src_id source_id)
{
    osEE_cortex_m_irqstub(source_id);
}
