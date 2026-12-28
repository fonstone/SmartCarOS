/**
 * @file    ee_cortex_m_int.c
 * @brief   Cortex-M interrupt controller initialization and ISR dispatch.
 */

#include "ee_internal.h"
#include "ee_cortex_m_irq_asm.h"

#if (defined(OSEE_HAS_ARTI))
#include "ee_oo_trace.h"
#endif /* OSEE_HAS_ARTI */

#if (!defined(OSEE_SINGLECORE))
#include "ee_oo_multicore.h"
#endif /* !OSEE_SINGLECORE */

#define OSEE_CORTEX_M_HND_ARRAY_SIZE (OSEE_CORTEX_M_MAX_SRC_ID)

static OsEE_cortex_m_hnd_type
    osEE_cortex_m_isr_vectors[OSEE_CORTEX_M_HND_ARRAY_SIZE];

void osEE_cortex_m_configure_isr(OsEE_isr_src_id source_id,
                                 OsEE_isr_prio priority,
                                 OsEE_bool is_enabled)
{
    if (source_id >= OSEE_CORTEX_M_OVERALL_EXC_NUM) {
        OsEE_reg const irqn =
            (OsEE_reg)(source_id - OSEE_CORTEX_M_OVERALL_EXC_NUM);

        if (irqn < OSEE_CORTEX_M_MAX_IRQ_NUM) {
            osEE_cortex_m_nvic_set_pri(irqn, priority);
            if (is_enabled == OSEE_TRUE) {
                OSEE_CORTEX_M_NVIC_INT_ENABLE(irqn);
            } else {
                OSEE_CORTEX_M_NVIC_INT_DISABLE(irqn);
            }
        }
    } else {
        osEE_cortex_m_exception_set_pri((OsEE_reg)source_id, priority);
    }
}

void osEE_cortex_m_int_init(void)
{
    OsEE_KDB *p_kdb;
    MemSize i;

    osEE_cortex_m_irq_init();
    for (i = 0U; i < OSEE_CORTEX_M_HND_ARRAY_SIZE; ++i) {
        osEE_cortex_m_isr_vectors[i].cat = OSEE_CORTEX_M_ISR_CAT_INVALID;
        osEE_cortex_m_isr_vectors[i].hnd.p_hnd_func = NULL;
    }

    osEE_cortex_m_exception_set_pri((OsEE_reg)14U,
                                    (OsEE_isr_prio)0x10U);
    osEE_cortex_m_exception_set_pri((OsEE_reg)15U,
                                    (OsEE_isr_prio)0x20U);

    p_kdb = osEE_get_kernel();
    if ((p_kdb != NULL) && (p_kdb->p_tdb_ptr_array != NULL)) {
        for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
            OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];
            OsEE_isr_src_id source_id;
            OsEE_isr_prio hw_prio;

            if (p_tdb == NULL) {
                continue;
            }
            if (p_tdb->task_type == OSEE_TASK_TYPE_ISR2) {
                source_id = p_tdb->hdb.isr2_src;
                if (source_id < OSEE_CORTEX_M_HND_ARRAY_SIZE) {
                    osEE_cortex_m_isr_vectors[source_id].cat =
                        OSEE_CORTEX_M_ISR_CAT_2;
                    osEE_cortex_m_isr_vectors[source_id].hnd.tid = p_tdb->tid;
                    hw_prio = (OsEE_isr_prio)
                        (OSEE_ISR2_VIRT_TO_HW_PRIO(p_tdb->ready_prio) <<
                         OSEE_CORTEX_M_ISR_PRIO_SHIFT);
                    osEE_cortex_m_configure_isr(source_id, hw_prio,
                                                OSEE_TRUE);
                }
            }
        }
    }
}

void osEE_cortex_m_register_isr1(OsEE_isr_src_id source_id,
                                 OsEE_void_cb p_handler)
{
    if ((source_id < OSEE_CORTEX_M_HND_ARRAY_SIZE) && (p_handler != NULL)) {
        osEE_cortex_m_isr_vectors[source_id].cat =
            OSEE_CORTEX_M_ISR_CAT_1;
        osEE_cortex_m_isr_vectors[source_id].hnd.p_hnd_func = p_handler;
    }
}

void osEE_cortex_m_register_isr2(OsEE_isr_src_id source_id, TaskType tid)
{
    if (source_id < OSEE_CORTEX_M_HND_ARRAY_SIZE) {
        osEE_cortex_m_isr_vectors[source_id].cat =
            OSEE_CORTEX_M_ISR_CAT_2;
        osEE_cortex_m_isr_vectors[source_id].hnd.tid = tid;
    }
}

void osEE_cortex_m_dispatch_isr(OsEE_isr_src_id source_id)
{
    OsEE_cortex_m_hnd_type *p_hnd;

    if (source_id >= OSEE_CORTEX_M_HND_ARRAY_SIZE) {
        return;
    }
#if (defined(OSEE_HAS_TIMING_PROTECTION))
    osEE_tp_isr_enter((uint8_t)source_id);
#endif /* OSEE_HAS_TIMING_PROTECTION */
#if (defined(OSEE_HAS_ARTI))
    osEE_arti_record_event(ARTI_EVENT_ISR_ENTER, source_id, 0U, 0U);
#endif /* OSEE_HAS_ARTI */
    p_hnd = &osEE_cortex_m_isr_vectors[source_id];
    if (p_hnd->cat == OSEE_CORTEX_M_ISR_CAT_2) {
        TaskType const tid = p_hnd->hnd.tid;
        if (tid != INVALID_TASK) {
            (void)osEE_activate_isr2(tid);
        }
    } else if (p_hnd->cat == OSEE_CORTEX_M_ISR_CAT_1) {
        if (p_hnd->hnd.p_hnd_func != NULL) {
            p_hnd->hnd.p_hnd_func();
        }
    }
#if (defined(OSEE_HAS_STACK_MONITORING))
    (void)osEE_stack_check_context(OSEE_STACK_CONTEXT_ISR,
                                   (const OsEE_stack *)osEE_get_SP());
#endif /* OSEE_HAS_STACK_MONITORING */
#if (defined(OSEE_HAS_TIMING_PROTECTION))
    osEE_tp_isr_exit((uint8_t)source_id);
#endif /* OSEE_HAS_TIMING_PROTECTION */
#if (defined(OSEE_HAS_ARTI))
    osEE_arti_record_event(ARTI_EVENT_ISR_EXIT, source_id, 0U, 0U);
#endif /* OSEE_HAS_ARTI */
    if (source_id >= OSEE_CORTEX_M_OVERALL_EXC_NUM) {
        osEE_cortex_m_nvic_clear_pending(
            (OsEE_reg)(source_id - OSEE_CORTEX_M_OVERALL_EXC_NUM));
    } else {
        osEE_cortex_m_exception_clear_pending((OsEE_reg)source_id);
    }
#if (!defined(OSEE_SINGLECORE))
    osEE_do_action_async();
#endif /* !OSEE_SINGLECORE */
}

void osEE_cortex_m_default_exception(void)
{
    osEE_cortex_m_exception_set_pending((OsEE_reg)3U);
}

#if (defined(OSEE_API_DYNAMIC))
FUNC(StatusType, OS_CODE)
    osEE_hal_set_isr2_source
(
    P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA) p_tdb,
    VAR(ISRSource, AUTOMATIC)                source_id
)
{
    OsEE_isr_prio hw_prio;

    if ((p_tdb == NULL) || (source_id >= OSEE_CORTEX_M_MAX_SRC_ID)) {
        return E_OS_ID;
    }
    p_tdb->hdb.isr2_src = (OsEE_isr_src_id)source_id;
    osEE_cortex_m_register_isr2((OsEE_isr_src_id)source_id, p_tdb->tid);
    hw_prio = (OsEE_isr_prio)
        (OSEE_ISR2_VIRT_TO_HW_PRIO(p_tdb->ready_prio) <<
         OSEE_CORTEX_M_ISR_PRIO_SHIFT);
    osEE_cortex_m_configure_isr((OsEE_isr_src_id)source_id, hw_prio,
                                OSEE_TRUE);
    return E_OK;
}
#endif /* OSEE_API_DYNAMIC */
