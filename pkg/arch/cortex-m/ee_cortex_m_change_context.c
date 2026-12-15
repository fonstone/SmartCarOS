/**
 * @file    ee_cortex_m_change_context.c
 * @brief   Cortex-M change-context / ISR2-end / terminate stack reclaim.
 */

#include "ee_internal.h"

void osEE_cortex_m_change_context_from_isr2_end(OsEE_TDB *p_from,
                                                OsEE_TDB *p_to)
{
    /* Clear PendSV latch before returning to the scheduler boundary. */
    osEE_cortex_m_exception_clear_pending((OsEE_reg)14U);
    osEE_change_context_from_task_end(p_from, p_to);
}

void osEE_cortex_m_scheduler_isr2_end(OsEE_TDB *p_from, OsEE_TDB *p_to)
{
    osEE_cortex_m_change_context_from_isr2_end(p_from, p_to);
}

void osEE_cortex_m_terminate_ctx_reclaim(OsEE_SCB *p_scb, OsEE_SDB *p_sdb)
{
    if ((p_scb == NULL) || (p_sdb == NULL) || (p_sdb->p_bos == NULL)) {
        return;
    }
    p_scb->p_prev_sp = (OsEE_stack *)p_sdb->p_bos;
    p_scb->p_tos = p_sdb->p_bos;
}

void osEE_cortex_m_terminate_stack_reclaim(OsEE_TDB *p_tdb)
{
    if ((p_tdb == NULL) || (p_tdb->hdb.p_scb == NULL) ||
        (p_tdb->hdb.p_sdb == NULL)) {
        return;
    }
    osEE_cortex_m_terminate_ctx_reclaim((OsEE_SCB *)p_tdb->hdb.p_scb,
                                        (OsEE_SDB *)p_tdb->hdb.p_sdb);
}
