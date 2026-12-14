/**
 * @file    ee_std_activation_cb.c
 * @brief   Standard task activation callbacks: running/restore wrapper,
 *          unexpected-return handling and Idle wrapper.
 */

#include "ee_internal.h"
#include "ee_std_activation_cb.h"
#include "ee_std_stack_monitoring.h"

#if (defined(OSEE_HAS_TIMING_PROTECTION))
#include "ee_oo_tp.h"
#endif /* OSEE_HAS_TIMING_PROTECTION */

#if (defined(OSEE_HAS_ARTI))
#include "ee_oo_trace.h"
#endif /* OSEE_HAS_ARTI */

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
#include "ee_oo_protection.h"
#endif /* OSEE_HAS_MEMORY_PROTECTION || OSEE_HAS_SERVICE_PROTECTION */

#if defined(__GNUC__)
#define OSEE_ACTIVATION_WEAK    __attribute__((weak))
#else
#define OSEE_ACTIVATION_WEAK
#endif

/* Optional MPU region switch for the task being activated.  Protected
 * builds may provide a strong implementation; the default is a no-op. */
OSEE_ACTIVATION_WEAK void osEE_hal_mp_setup_ranges(OsEE_CDB *p_cdb,
                                                   OsEE_TDB *p_tdb)
{
  (void)p_cdb;
  (void)p_tdb;
}

/* Application restart check hook (Phase H).  Default is a no-op. */
OSEE_ACTIVATION_WEAK void osEE_scheduler_task_check_app_restart(
  OsEE_TDB *p_tdb_to)
{
  (void)p_tdb_to;
}

void osEE_task_time_start(OsEE_TDB *p_tdb)
{
#if (defined(OSEE_HAS_TIMING_PROTECTION))
  if (p_tdb != NULL) {
    osEE_tp_task_start((TaskType)p_tdb->tid);
  }
#else
  (void)p_tdb;
#endif
}

void osEE_task_time_stop(OsEE_TDB *p_tdb)
{
#if (defined(OSEE_HAS_TIMING_PROTECTION))
  if (p_tdb != NULL) {
    osEE_tp_task_stop((TaskType)p_tdb->tid);
  }
#else
  (void)p_tdb;
#endif
}

void osEE_curr_task_time_stop(void)
{
#if (defined(OSEE_HAS_TIMING_PROTECTION))
  OsEE_CDB *p_cdb = osEE_get_curr_core();
  if ((p_cdb != NULL) && (p_cdb->p_ccb != NULL)) {
    osEE_task_time_stop(p_cdb->p_ccb->p_curr);
  }
#endif
}

void osEE_scheduler_task_prehook(OsEE_CCB *p_ccb, OsEE_TDB *p_tdb_to)
{
  if ((p_ccb == NULL) || (p_tdb_to == NULL)) {
    return;
  }

  /* Call PreTaskHook only when scheduling a real TASK (not ISR2/Idle). */
  if (p_tdb_to->task_type <= OSEE_TASK_TYPE_EXTENDED) {
#if (defined(OSEE_HAS_PRETASKHOOK))
    if (p_ccb->p_last_tdb_hook != p_tdb_to) {
      p_ccb->p_last_tdb_hook = p_tdb_to;
      osEE_call_pre_task_hook(p_ccb);
    }
#endif /* OSEE_HAS_PRETASKHOOK */
#if (defined(OSEE_HAS_ARTI))
    osEE_trace_record(OSEE_TRACE_TASK_START, (uint16_t)p_tdb_to->tid, 0U);
#endif /* OSEE_HAS_ARTI */
#if (defined(OSEE_HAS_CONTEXT))
    p_ccb->os_context = OSEE_TASK_CTX;
#endif /* OSEE_HAS_CONTEXT */
  } else {
#if (defined(OSEE_HAS_CONTEXT))
    if (p_tdb_to->task_type == OSEE_TASK_TYPE_ISR2) {
      p_ccb->os_context = OSEE_TASK_ISR2_CTX;
    } else {
      p_ccb->os_context = OSEE_IDLE_CTX;
    }
#endif /* OSEE_HAS_CONTEXT */
  }
}

void osEE_scheduler_task_restore_status(OsEE_CCB *p_ccb, OsEE_TDB *p_tdb_to)
{
  OsEE_CDB *p_cdb;

  if ((p_ccb == NULL) || (p_tdb_to == NULL)) {
    return;
  }
  p_cdb = (OsEE_CDB *)p_ccb->p_cdb;
  if (p_cdb == NULL) {
    p_cdb = osEE_get_curr_core();
  }

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
  osEE_hal_mp_setup_ranges(p_cdb, p_tdb_to);
#else
  (void)p_cdb;
#endif

  p_tdb_to->p_tcb->status = OSEE_TASK_RUNNING;
  osEE_task_time_start(p_tdb_to);
  osEE_scheduler_task_check_app_restart(p_tdb_to);
  osEE_scheduler_task_prehook(p_ccb, p_tdb_to);
  osEE_stack_monitoring(p_ccb);

#if (defined(OSEE_SCHEDULER_GLOBAL))
  {
    P2VAR(OsEE_spin_lock, AUTOMATIC, OS_APPL_DATA)
      p_lock_to_be_released = p_ccb->p_lock_to_be_released;

    osEE_unlock_kernel();
    if (p_lock_to_be_released != NULL) {
      osEE_hal_spin_unlock(p_lock_to_be_released);
      p_ccb->p_lock_to_be_released = NULL;
    }
  }
#endif /* OSEE_SCHEDULER_GLOBAL */
}

FUNC(void, OS_CODE)
  osEE_scheduler_task_wrapper_restore
(
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA)  p_tdb_to
)
{
  CONSTP2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb = osEE_get_curr_core();
  CONSTP2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb =
    (p_cdb != NULL) ? p_cdb->p_ccb : NULL;

  osEE_scheduler_task_restore_status((OsEE_CCB *)p_ccb, p_tdb_to);
}

void osEE_release_all_m(OsEE_TDB *p_tdb)
{
#if (defined(OSEE_HAS_MUTEX))
  OsEE_TCB *p_tcb;

  if ((p_tdb == NULL) || (p_tdb->p_tcb == NULL)) {
    return;
  }
  p_tcb = p_tdb->p_tcb;

  while (p_tcb->p_first_mtx != NULL) {
    OsEE_MDB *p_mdb = p_tcb->p_first_mtx;
    OsEE_MCB *p_mcb = p_mdb->p_mcb;
    StatusType err = E_OS_RESOURCE;

    p_tcb->p_first_mtx = p_mcb->p_next;
#if (defined(OSEE_HAS_CHECKS))
    p_mcb->locked = OSEE_FALSE;
#endif
#if (!defined(OSEE_SINGLECORE))
    if (p_mdb->mtx_type == OSEE_MUTEX_SPINLOCK) {
      err = E_OS_SPINLOCK;
      if (p_mdb->p_lock != NULL) {
        osEE_hal_spin_unlock(p_mdb->p_lock);
      }
    } else
#endif /* !OSEE_SINGLECORE */
    {
      p_tcb->current_prio = p_mcb->prev_prio;
    }
    {
      OsEE_CDB *p_cdb = osEE_get_curr_core();
      if ((p_cdb != NULL) && (p_cdb->p_ccb != NULL)) {
        osEE_call_error_hook(p_cdb->p_ccb, err);
      }
    }
  }
#else
  (void)p_tdb;
#endif /* OSEE_HAS_MUTEX */
}

void osEE_terminate_activation(OsEE_TDB *p_tdb, OsEE_kernel_cb kernel_cb)
{
  if (p_tdb == NULL) {
    return;
  }
  osEE_hal_terminate_activation(&p_tdb->hdb, kernel_cb);
}

void osEE_oo_task_not_terminated(OsEE_CCB *p_ccb, OsEE_TDB *p_to_term)
{
  if (p_ccb == NULL) {
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    if (p_cdb != NULL) {
      p_ccb = p_cdb->p_ccb;
    }
  }
  if (p_to_term == NULL) {
    return;
  }

  (void)osEE_hal_begin_nested_primitive();
  osEE_curr_task_time_stop();

  if (p_ccb != NULL) {
    if (p_to_term->task_type == OSEE_TASK_TYPE_ISR2) {
#if (defined(OSEE_HAS_CHECKS))
      if (osEE_check_disableint(p_ccb)) {
        osEE_call_error_hook(p_ccb, E_OS_DISABLEDINT);
      }
#else
      if ((p_ccb->s_isr_all_cnt > 0U) || (p_ccb->s_isr_os_cnt > 0U) ||
          (p_ccb->d_isr_all_cnt > 0U)) {
        osEE_call_error_hook(p_ccb, E_OS_DISABLEDINT);
      }
#endif
    } else if (p_to_term->task_type <= OSEE_TASK_TYPE_EXTENDED) {
      osEE_call_error_hook(p_ccb, E_OS_MISSINGEND);
    }
  }

  osEE_release_all_m(p_to_term);
  osEE_terminate_activation(p_to_term, OSEE_KERNEL_TERMINATE_ACTIVATION_CB);
}

FUNC(void, OS_CODE)
  osEE_scheduler_task_wrapper_run
(
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA)  p_tdb_to
)
{
  CONST(TaskPrio, AUTOMATIC) task_prio = p_tdb_to->p_tcb->current_prio;
  CONSTP2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb = osEE_get_curr_core();
  CONSTP2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb =
    (p_cdb != NULL) ? p_cdb->p_ccb : NULL;

  osEE_scheduler_task_restore_status((OsEE_CCB *)p_ccb, p_tdb_to);

  if (p_tdb_to->task_type == OSEE_TASK_TYPE_IDLE) {
    /* Idle runs with interrupts enabled at the lowest level. */
    osEE_hal_set_ipl(0U);
    osEE_hal_enableIRQ();
  } else if (task_prio < OSEE_ISR_ALL_PRIO) {
    /* Set-up IPL at current TASK level in addition to enable IRQ */
    osEE_hal_set_ipl(task_prio);
    osEE_hal_enableIRQ();
  } else {
    osEE_hal_set_ipl(task_prio);
  }

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
  osEE_hal_mp_run_task_func(p_tdb_to->task_func);
#else
  if (p_tdb_to->task_func != NULL) {
    p_tdb_to->task_func();
  }
#endif

  /* Unexpected TASK function return */
  osEE_oo_task_not_terminated((OsEE_CCB *)p_ccb, p_tdb_to);
}

FUNC(void, OS_CODE)
  osEE_idle_hook_wrapper
(
  void
)
{
  CONSTP2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA)
    p_cdb = osEE_get_curr_core();
#if (defined(OSEE_HAS_AUTOSTART_TASK))
  /* Schedule Here: Autostart TASKs */
  CONST(OsEE_reg, AUTOMATIC) flags = osEE_begin_primitive();
  (void)osEE_scheduler_task_preemption_point(osEE_get_kernel(), p_cdb);
  osEE_end_primitive(flags);
#endif /* OSEE_HAS_AUTOSTART_TASK */
  while (p_cdb->p_ccb->os_status == OSEE_KERNEL_STARTED) {
#if (defined(OSEE_HAS_IDLEHOOK)) || (defined(OSEE_API_DYNAMIC))
    CONST(TaskFunc, AUTOMATIC) p_idle_hook = p_cdb->p_idle_hook;
    if (p_idle_hook != NULL) {
      p_idle_hook();
    }
#else
    ; /* Empty Endless Loop */
#endif /* OSEE_HAS_IDLEHOOK || OSEE_API_DYNAMIC */
  }
  osEE_idle_task_terminate(p_cdb->p_idle_task);
}
