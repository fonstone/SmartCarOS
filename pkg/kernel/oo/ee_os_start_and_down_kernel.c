/**
 * @file    ee_os_start_and_down_kernel.c
 * @brief   Kernel behaviour layer for OS start and shutdown services.
 *
 * Implements the five-state life cycle, KDB/CCB start-up initialisation,
 * multicore start/shutdown barriers, application mode resolution, ordered
 * shutdown cleanup, ControlIdle and the Idle task low-power loop.
 */

#include "ee_os_start_and_down_kernel.h"
#include "ee_os_start_and_down_api.h"
#include "ee_internal.h"
#include "ee_oo_api_osek.h"

#if (defined(OSEE_HAS_IOC))
#include "ee_oo_ioc.h"
#endif /* OSEE_HAS_IOC */
#if (defined(OSEE_HAS_SCHEDULE_TABLES))
#include "ee_oo_schedule_table.h"
#endif /* OSEE_HAS_SCHEDULE_TABLES */
#if (defined(OSEE_HAS_SPINLOCKS))
#include "ee_oo_spinlock.h"
#endif /* OSEE_HAS_SPINLOCKS */
#if defined(OSEE_HAS_PROTECTION_API)
#include "ee_oo_protection.h"
#endif /* OSEE_HAS_PROTECTION_API */

#if (!defined(OSEE_SINGLECORE))
#include "ee_oo_multicore.h"
#include "ee_oo_rpc.h"
#endif /* !OSEE_SINGLECORE */

#if defined(__GNUC__)
#define OSEE_START_WEAK __attribute__((weak))
#else
#define OSEE_START_WEAK
#endif

#if (!defined(OSEE_SINGLECORE))
static boolean osEE_hw_counters_started = FALSE;

static void osEE_barrier2_sync_cb(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_KCB *p_kcb;

    if (p_kdb == NULL) {
        return;
    }
    p_kcb = p_kdb->p_kcb;
    p_kdb->ar_shutdown_mask = (CoreMaskType)0U;
    if (p_kcb != NULL) {
        p_kcb->ar_shutdown_mask = (CoreMaskType)0U;
    }
}

static void osEE_barrier3_sync_cb(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();

    if ((p_kdb != NULL) && (p_kdb->initError == OSEE_FALSE) &&
        (osEE_hw_counters_started == FALSE)) {
        osEE_hw_counters_started = TRUE;
        osEE_counter_start_hardware_counters();
    }
}

static void osEE_start_hw_counters_once(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();

    if ((p_kdb != NULL) && (p_kdb->initError == OSEE_FALSE) &&
        (osEE_hw_counters_started == FALSE)) {
        osEE_hw_counters_started = TRUE;
        osEE_counter_start_hardware_counters();
    }
}
#endif /* !OSEE_SINGLECORE */

#if (!defined(osEE_hal_disable_all_irq))
#define osEE_hal_disable_all_irq() osEE_hal_disableIRQ()
#endif /* !osEE_hal_disable_all_irq */

static CoreMaskType osEE_core_mask_of(CoreIdType core_id)
{
    if ((OsEE_reg)core_id >= (OsEE_reg)(sizeof(CoreMaskType) * 8U)) {
        return (CoreMaskType)0U;
    }
    return (CoreMaskType)((CoreMaskType)1U << core_id);
}

static CoreMaskType osEE_core_mask_for_count(CoreNumType core_num)
{
    if (core_num == 0U) {
        return (CoreMaskType)0U;
    }
    if ((OsEE_reg)core_num >= (OsEE_reg)(sizeof(CoreMaskType) * 8U)) {
        return (CoreMaskType)(~((CoreMaskType)0U));
    }
    return (CoreMaskType)(((CoreMaskType)1U << core_num) - (CoreMaskType)1U);
}

static OsEE_TDB *osEE_find_idle_tdb(OsEE_CDB *p_cdb, OsEE_KDB *p_kdb)
{
    MemSize i;
    OsEE_TDB *p_fallback = NULL;
#if (!defined(OSEE_SINGLECORE))
    CoreIdType const core_id = (p_cdb != NULL) ? p_cdb->core_id
                                               : osEE_get_curr_core_id();
#endif

    if ((p_cdb != NULL) && (p_cdb->p_idle_task != NULL)) {
        return p_cdb->p_idle_task;
    }
    if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL)) {
        return NULL;
    }
#if (!defined(OSEE_SINGLECORE)) && (defined(OSEE_TASK_ARRAY_SIZE))
    if ((core_id < (CoreIdType)OS_CORE_MAX_NUM) &&
        (p_kdb->tdb_array_size >
         (MemSize)(OSEE_TASK_ARRAY_SIZE + (MemSize)core_id))) {
        OsEE_TDB *p_candidate =
            (*p_kdb->p_tdb_ptr_array)[OSEE_TASK_ARRAY_SIZE +
                                      (MemSize)core_id];

        if ((p_candidate != NULL) &&
            (p_candidate->task_type == OSEE_TASK_TYPE_IDLE)) {
            return p_candidate;
        }
    }
#endif
    for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
        OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];

        if ((p_tdb != NULL) &&
            (p_tdb->task_type == OSEE_TASK_TYPE_IDLE)) {
#if (!defined(OSEE_SINGLECORE))
            if (p_tdb->orig_core_id == core_id) {
                return p_tdb;
            }
            if (p_fallback == NULL) {
                p_fallback = p_tdb;
            }
#else
            return p_tdb;
#endif
        }
    }
    return p_fallback;
}

static void osEE_record_start_error(StatusType error, OsEE_bool notify)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;

    if (p_kdb != NULL) {
        p_kdb->initError = OSEE_TRUE;
        p_kdb->initErrorCode = error;
#if (!defined(OSEE_SINGLECORE))
        if (p_kdb->p_kcb != NULL) {
            p_kdb->p_kcb->init_error = error;
        }
#endif /* !OSEE_SINGLECORE */
    }
    if ((p_ccb != NULL) && (notify == OSEE_TRUE)) {
        p_ccb->last_error = error;
        osEE_set_service_id(p_ccb, OSServiceId_StartOS);
        osEE_call_error_hook(p_ccb, error);
    }
}

/*==============================================================================
 * Weak HAL hooks (architectures / tests override with strong definitions)
 *============================================================================*/

OSEE_START_WEAK FUNC(void, OS_CODE) osEE_hal_nop(void)
{
}

OSEE_START_WEAK FUNC(void, OS_CODE) osEE_hal_sleep(void)
{
}

OSEE_START_WEAK FUNC(void, OS_CODE) osEE_cpu_shutdown(void)
{
    osEE_hal_disableIRQ();
}

OSEE_START_WEAK FUNC(void, OS_CODE) osEE_hal_start_hardware_counter(void)
{
}

OSEE_START_WEAK FUNC(void, OS_CODE) osEE_hal_stop_hardware_counter(void)
{
}

OSEE_START_WEAK FUNC(void, OS_CODE) osEE_idle_wdg_feed(void)
{
}

#if (!defined(OSEE_SINGLECORE))
OSEE_START_WEAK void osEE_hal_spin_init_lock(OsEE_spin_lock *p_lock)
{
    if (p_lock != NULL) {
        *p_lock = 0U;
    }
}
#endif /* !OSEE_SINGLECORE */

/*==============================================================================
 * Data initialization (reset path, KDB/CCB and Idle task)
 *============================================================================*/

FUNC(void, OS_CODE) osEE_barrier_init
(
  P2VAR(OsEE_barrier_t, AUTOMATIC, OS_APPL_DATA) p_barrier,
  VAR(CoreNumType, AUTOMATIC)                    core_num
)
{
    if (p_barrier == NULL) {
        return;
    }
    p_barrier->wait_mask = osEE_core_mask_for_count(core_num);
    p_barrier->enter_mask = (CoreMaskType)0U;
    p_barrier->exit_mask = (CoreMaskType)0U;
    p_barrier->p_synch_cb = NULL;
#if (!defined(OSEE_SINGLECORE))
    osEE_hal_spin_init_lock(&p_barrier->lock);
#else
    p_barrier->lock = 0U;
#endif /* !OSEE_SINGLECORE */
}

FUNC(void, OS_CODE) osEE_sync_cores
(
  P2VAR(OsEE_barrier_t, AUTOMATIC, OS_APPL_DATA) p_barrier
)
{
    CoreIdType core_id;
    CoreMaskType core_mask;

    if (p_barrier == NULL) {
        return;
    }
    core_id = osEE_get_curr_core_id();
    core_mask = osEE_core_mask_of(core_id);
    if (core_mask == (CoreMaskType)0U) {
        return;
    }

#if (!defined(OSEE_SINGLECORE))
    osEE_hal_spin_lock(&p_barrier->lock);
#endif /* !OSEE_SINGLECORE */
    p_barrier->enter_mask |= core_mask;

    if (p_barrier->enter_mask == p_barrier->wait_mask) {
        /* Last arrived core executes the callback before releasing. */
        if (p_barrier->p_synch_cb != NULL) {
            p_barrier->p_synch_cb();
        }
        p_barrier->enter_mask = (CoreMaskType)0U;
        p_barrier->exit_mask = p_barrier->wait_mask;
    } else {
        /* Wait until all participating cores reached this round. */
        while ((p_barrier->exit_mask & core_mask) == (CoreMaskType)0U) {
#if (!defined(OSEE_SINGLECORE))
            osEE_hal_spin_unlock(&p_barrier->lock);
#endif /* !OSEE_SINGLECORE */
            osEE_hal_nop();
#if (!defined(OSEE_SINGLECORE))
            osEE_hal_spin_lock(&p_barrier->lock);
#endif /* !OSEE_SINGLECORE */
        }
    }

    /* Each core clears its own exit bit before returning. */
    p_barrier->exit_mask &=
        (CoreMaskType)(~core_mask);
#if (!defined(OSEE_SINGLECORE))
    osEE_hal_spin_unlock(&p_barrier->lock);
#endif /* !OSEE_SINGLECORE */
}

FUNC(void, OS_CODE) osEE_kcb_data_init(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    CoreMaskType master_mask;

    if (p_kdb == NULL) {
        return;
    }

    p_kdb->osState = OS_STATE_INITIALIZED;
    master_mask = osEE_core_mask_of(OS_CORE_ID_MASTER);
    p_kdb->ar_core_mask = master_mask;
    p_kdb->ar_shutdown_mask = (CoreMaskType)0U;
    p_kdb->ar_num_core_started = (master_mask != (CoreMaskType)0U) ? 1U : 0U;
    p_kdb->activeAppMode = INVALID_APPMODE;
    p_kdb->initError = OSEE_FALSE;
    p_kdb->initErrorCode = E_OK;

#if (!defined(OSEE_SINGLECORE))
    osEE_hal_spin_init_lock(&p_kdb->p_lock);
    if (p_kdb->core_num == (CoreNumType)0U) {
        p_kdb->core_num = (CoreNumType)OS_CORE_NUM;
    }
    if (p_kdb->core_num > (CoreNumType)OS_CORE_MAX_NUM) {
        p_kdb->core_num = (CoreNumType)OS_CORE_MAX_NUM;
    }
    osEE_hw_counters_started = FALSE;
    if (p_kdb->p_kcb != NULL) {
        OsEE_KCB *p_kcb = p_kdb->p_kcb;

        p_kcb->ar_core_mask = master_mask;
        p_kcb->not_ar_core_mask = (CoreMaskType)0U;
        p_kcb->ar_shutdown_mask = (CoreMaskType)0U;
        p_kcb->ar_num_core_started =
            (master_mask != (CoreMaskType)0U) ? (CoreNumType)1U
                                              : (CoreNumType)0U;
        p_kcb->init_error = E_OK;
        p_kcb->global_shutdown_flag = FALSE;
        osEE_hal_spin_init_lock(&p_kcb->lock);
    }
    osEE_barrier_init(&p_kdb->start_barrier_1, p_kdb->core_num);
    osEE_barrier_init(&p_kdb->start_barrier_2, p_kdb->core_num);
    osEE_barrier_init(&p_kdb->start_barrier_3, p_kdb->core_num);
    osEE_barrier_init(&p_kdb->shutdown_barrier, p_kdb->core_num);
    p_kdb->start_barrier_2.p_synch_cb = osEE_barrier2_sync_cb;
    p_kdb->start_barrier_3.p_synch_cb = osEE_barrier3_sync_cb;
#else
    p_kdb->p_lock = 0U;
    osEE_barrier_init(&p_kdb->start_barrier_1, OS_CORE_NUM);
    osEE_barrier_init(&p_kdb->start_barrier_2, OS_CORE_NUM);
    osEE_barrier_init(&p_kdb->start_barrier_3, OS_CORE_NUM);
    osEE_barrier_init(&p_kdb->shutdown_barrier, OS_CORE_NUM);
#endif /* !OSEE_SINGLECORE */
}

static void osEE_ccb_data_init_for_core
(
  P2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb,
  VAR(CoreIdType, AUTOMATIC)               core_id
)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_CDB *p_cdb;

    if (p_ccb == NULL) {
        return;
    }

#if (defined(OSEE_SINGLECORE))
    (void)core_id;
    if (p_ccb->p_cdb == NULL) {
        p_ccb->p_cdb = osEE_get_curr_core();
    }
#else
    if (p_ccb->p_cdb == NULL) {
        p_ccb->p_cdb = osEE_get_core(core_id);
    }
    if (p_ccb->p_cdb == NULL) {
        p_ccb->p_cdb = osEE_get_curr_core();
    }
#endif /* OSEE_SINGLECORE */
    p_cdb = p_ccb->p_cdb;
    if (p_cdb != NULL) {
        p_cdb->p_ccb = p_ccb;
#if (!defined(OSEE_SINGLECORE))
        p_cdb->core_id = core_id;
#endif /* !OSEE_SINGLECORE */
    }

    p_ccb->p_curr = osEE_find_idle_tdb(p_cdb, p_kdb);
    if ((p_cdb != NULL) && (p_cdb->p_idle_task == NULL) &&
        (p_ccb->p_curr != NULL)) {
        p_cdb->p_idle_task = p_ccb->p_curr;
    }
    p_ccb->p_curr_app = NULL;
    p_ccb->p_next = NULL;
    p_ccb->p_stk_sn = NULL;
#if (!defined(OSEE_SCHEDULER_GLOBAL))
#if (defined(OSEE_RQ_MULTIQUEUE))
    {
        MemSize q;

        for (q = 0U; q < (MemSize)OSEE_RQ_PRIO_NUM; ++q) {
            p_ccb->rq.queue[q].p_head = NULL;
            p_ccb->rq.queue[q].p_tail = NULL;
        }
        p_ccb->rq.mask = (OsEE_rq_mask)0U;
    }
#else
    p_ccb->rq = NULL;
#endif /* OSEE_RQ_MULTIQUEUE */
#endif /* !OSEE_SCHEDULER_GLOBAL */
    if ((p_kdb != NULL) && (p_kdb->p_sn_array != NULL) &&
        (p_kdb->sn_array_size > 0U)) {
        p_ccb->p_free_sn = &(*p_kdb->p_sn_array)[0U];
    } else {
        p_ccb->p_free_sn = NULL;
    }
#if (defined(OSEE_API_DYNAMIC))
    if ((p_kdb != NULL) && (p_kdb->p_sn_array != NULL)) {
        p_ccb->free_sn_counter = p_kdb->sn_array_size;
    }
#endif /* OSEE_API_DYNAMIC */

    p_ccb->os_status = OSEE_KERNEL_STOPPED;
    p_ccb->app_mode = INVALID_APPMODE;
    p_ccb->last_error = E_OK;
#if (defined(OSEE_USEPARAMETERACCESS)) || (defined(OSEE_HAS_ORTI))
    p_ccb->service_id = OSServiceId_StartOS;
#endif /* OSEE_USEPARAMETERACCESS || OSEE_HAS_ORTI */
#if (defined(OSEE_USEPARAMETERACCESS))
    p_ccb->api_param1.num_param = 0U;
    p_ccb->api_param2.num_param = 0U;
    p_ccb->api_param3.num_param = 0U;
#endif /* OSEE_USEPARAMETERACCESS */
    p_ccb->os_context = OSEE_IDLE_CTX;
#if (defined(OSEE_HAS_PRETASKHOOK))
    p_ccb->p_last_tdb_hook = NULL;
#endif /* OSEE_HAS_PRETASKHOOK */
    p_ccb->prev_s_isr_all_status = (OsEE_reg)0U;
    p_ccb->prev_s_isr_os_status = (OsEE_reg)0U;
    p_ccb->s_isr_all_cnt = 0U;
    p_ccb->s_isr_os_cnt = 0U;
    p_ccb->d_isr_all_cnt = 0U;
#if (!defined(OSEE_SINGLECORE))
    p_ccb->core_id = core_id;
    osEE_multicore_ccb_init(p_ccb);
    if (core_id < (CoreIdType)OS_CORE_MAX_NUM) {
        p_ccb->is_autosar_core = TRUE;
        if ((p_kdb != NULL) && (p_kdb->p_kcb != NULL)) {
            CoreMaskType const bit =
                (CoreMaskType)((CoreMaskType)1U << core_id);

            if ((p_kdb->p_kcb->not_ar_core_mask & bit) !=
                (CoreMaskType)0U) {
                p_ccb->is_autosar_core = FALSE;
            }
        }
        if (p_kdb != NULL) {
            p_kdb->p_ccb_table[core_id] = p_ccb;
        }
    }
#else
    (void)core_id;
    p_ccb->p_lock = 0U;
#endif /* !OSEE_SINGLECORE */
    p_ccb->coreState = OS_STATE_INITIALIZED;
    p_ccb->idle_halt_enable = OSEE_FALSE;
}

FUNC(void, OS_CODE) osEE_ccb_data_init
(
  P2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb
)
{
    osEE_ccb_data_init_for_core(p_ccb, osEE_get_curr_core_id());
}

static void osEE_idle_task_init_for_cdb(OsEE_CDB *p_cdb)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
    OsEE_TDB *p_idle = osEE_find_idle_tdb(p_cdb, p_kdb);
    OsEE_TCB *p_tcb;

    if (p_idle == NULL) {
        return;
    }

    p_tcb = p_idle->p_tcb;
    if (p_tcb == NULL) {
        return;
    }
    p_tcb->status = OSEE_TASK_RUNNING;
    p_tcb->current_prio = PRIO_IDLE;
    p_tcb->current_num_of_act = 1U;
#if (defined(OSEE_HAS_EVENTS))
    p_tcb->event_mask = 0U;
    p_tcb->wait_mask = 0U;
#endif /* OSEE_HAS_EVENTS */
#if (defined(OSEE_HAS_MUTEX))
    p_tcb->p_first_mtx = NULL;
#endif /* OSEE_HAS_MUTEX */
#if (defined(OSEE_ALLOW_TASK_MIGRATION))
    p_tcb->current_core_id =
        (p_cdb != NULL) ? p_cdb->core_id : osEE_get_curr_core_id();
#endif /* OSEE_ALLOW_TASK_MIGRATION */

    if (p_cdb != NULL) {
        p_cdb->p_idle_task = p_idle;
    }
    if (p_ccb != NULL) {
        p_ccb->p_curr = p_idle;
    }
}

FUNC(void, OS_CODE) osEE_idle_task_init(void)
{
    osEE_idle_task_init_for_cdb(osEE_get_curr_core());
}

static void osEE_init_task_tcb(OsEE_TDB *p_tdb)
{
    OsEE_TCB *p_tcb;

    if ((p_tdb == NULL) || (p_tdb->task_type == OSEE_TASK_TYPE_IDLE)) {
        return;
    }
    p_tcb = p_tdb->p_tcb;
    if (p_tcb == NULL) {
        return;
    }
    p_tcb->status = OSEE_TASK_SUSPENDED;
    p_tcb->current_num_of_act = 0U;
    p_tcb->current_prio = p_tdb->ready_prio;
#if (defined(OSEE_HAS_EVENTS))
    p_tcb->event_mask = 0U;
    p_tcb->wait_mask = 0U;
#endif /* OSEE_HAS_EVENTS */
#if (defined(OSEE_HAS_MUTEX))
    p_tcb->p_first_mtx = NULL;
#endif /* OSEE_HAS_MUTEX */
#if (defined(OSEE_ALLOW_TASK_MIGRATION))
    p_tcb->current_core_id = p_tdb->orig_core_id;
#endif /* OSEE_ALLOW_TASK_MIGRATION */
}

void osEE_kernel_data_init(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_CDB *p_cdb;
    OsEE_CCB *p_ccb;
    MemSize i;
#if (!defined(OSEE_SINGLECORE))
    CoreIdType const core_id = osEE_get_curr_core_id();
#endif /* !OSEE_SINGLECORE */

#if (defined(OSEE_SINGLECORE))
    p_cdb = &CDB;
    p_ccb = &CCB;
    p_ccb->p_cdb = p_cdb;
    p_cdb->p_ccb = p_ccb;
#else
    osEE_multicore_init();
    p_cdb = osEE_get_curr_core();
    if (p_cdb == NULL) {
        return;
    }
    p_ccb = p_cdb->p_ccb;
    if (p_ccb == NULL) {
        p_ccb = osEE_get_ccb(core_id);
    }
    if (p_ccb == NULL) {
        return;
    }
    p_ccb->p_cdb = p_cdb;
    p_cdb->p_ccb = p_ccb;
#endif /* OSEE_SINGLECORE */
#if (defined(OSEE_API_DYNAMIC))
    osEE_os_init();
#if (!defined(OSEE_SINGLECORE))
    osEE_multicore_init();
    p_cdb = osEE_get_curr_core();
    if (p_cdb == NULL) {
        return;
    }
    p_ccb = p_cdb->p_ccb;
    if (p_ccb == NULL) {
        p_ccb = osEE_get_ccb(core_id);
    }
    if (p_ccb == NULL) {
        return;
    }
    p_ccb->p_cdb = p_cdb;
    p_cdb->p_ccb = p_ccb;
#endif /* !OSEE_SINGLECORE */
#endif /* OSEE_API_DYNAMIC */

    if (p_kdb != NULL) {
        if ((p_kdb->p_sn_array != NULL) && (p_kdb->sn_array_size > 0U)) {
            for (i = 0U; i < p_kdb->sn_array_size; ++i) {
                (*p_kdb->p_sn_array)[i].p_tdb = NULL;
                if ((i + 1U) < p_kdb->sn_array_size) {
                    (*p_kdb->p_sn_array)[i].p_next =
                        &(*p_kdb->p_sn_array)[i + 1U];
                } else {
                    (*p_kdb->p_sn_array)[i].p_next = NULL;
                }
            }
        }
    }

    osEE_kcb_data_init();
#if (defined(OSEE_SINGLECORE))
    osEE_ccb_data_init(p_ccb);
#else
    osEE_ccb_data_init_for_core(p_ccb, core_id);
#endif /* OSEE_SINGLECORE */

    if (p_kdb != NULL) {
        if (p_cdb->p_idle_task == NULL) {
            p_cdb->p_idle_task = osEE_find_idle_tdb(p_cdb, p_kdb);
        }
        if (p_kdb->p_tdb_ptr_array != NULL) {
            for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
                osEE_init_task_tcb((*p_kdb->p_tdb_ptr_array)[i]);
            }
        }
    }
    osEE_idle_task_init_for_cdb(p_cdb);
#if defined(OSEE_HAS_PROTECTION_API)
    osEE_protection_init();
#endif /* OSEE_HAS_PROTECTION_API */
}

FUNC(void, OS_CODE) osEE_kernel_data_init_core
(
  VAR(CoreIdType, AUTOMATIC) core_id
)
{
#if (defined(OSEE_SINGLECORE))
    (void)core_id;
    osEE_kernel_data_init();
#else
    OsEE_CDB *p_cdb = NULL;
    OsEE_CCB *p_ccb = NULL;
    OsEE_KDB *p_kdb = osEE_get_kernel();
    MemSize i;

    if (core_id >= (CoreIdType)OS_CORE_MAX_NUM) {
        return;
    }
    if ((p_kdb != NULL) && (p_kdb->p_ccb_table[core_id] != NULL)) {
        p_ccb = p_kdb->p_ccb_table[core_id];
    }
    if (p_ccb == NULL) {
        p_cdb = osEE_get_core(core_id);
        if (p_cdb != NULL) {
            p_ccb = p_cdb->p_ccb;
        }
    }
    if (p_ccb == NULL) {
        return;
    }
    if (p_ccb->p_cdb != NULL) {
        p_cdb = (OsEE_CDB *)p_ccb->p_cdb;
    }
    if (p_cdb == NULL) {
        p_cdb = osEE_get_core(core_id);
    }
    if (p_cdb == NULL) {
        return;
    }
    p_cdb->core_id = core_id;
    p_ccb->p_cdb = p_cdb;
    p_cdb->p_ccb = p_ccb;
    osEE_ccb_data_init_for_core(p_ccb, core_id);
    if ((p_kdb != NULL) && (p_kdb->p_tdb_ptr_array != NULL)) {
        for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
            OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];

            if ((p_tdb != NULL) && (p_tdb->orig_core_id == core_id)) {
                osEE_init_task_tcb(p_tdb);
            }
        }
    }
    osEE_idle_task_init_for_cdb(p_cdb);
#endif /* OSEE_SINGLECORE */
}

/*==============================================================================
 * StartOS pre-checks, mode resolution and autostart
 *============================================================================*/

OSEE_START_WEAK FUNC(OsEE_bool, OS_CODE) osEE_check_stack_config(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    MemSize i;

    if (p_kdb == NULL) {
        return OSEE_FALSE;
    }
    if (p_kdb->p_tdb_ptr_array == NULL) {
        return (p_kdb->tdb_array_size == 0U) ? OSEE_TRUE : OSEE_FALSE;
    }
    for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
        OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];
        OsEE_HDB *p_hdb;

        if ((p_tdb == NULL) || (p_tdb->p_tcb == NULL)) {
            return OSEE_FALSE;
        }
        p_hdb = (OsEE_HDB *)&p_tdb->hdb;
        if (p_hdb->p_sdb != NULL) {
            if (p_hdb->p_sdb->stack_size == 0U) {
                return OSEE_FALSE;
            }
            if ((p_hdb->p_sdb->stack_size != (MemSize)OSEE_SYSTEM_STACK) &&
                (p_hdb->p_sdb->p_bos == NULL)) {
                return OSEE_FALSE;
            }
            if (p_hdb->p_scb == NULL) {
                return OSEE_FALSE;
            }
        }
    }
    return OSEE_TRUE;
}

OSEE_START_WEAK FUNC(OsEE_bool, OS_CODE) osEE_check_irq_config(void)
{
    return OSEE_TRUE;
}

FUNC(void, OS_CODE) osEE_StartOS_checks(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();

    if (p_kdb == NULL) {
        return;
    }
#if (defined(OS_TASK_NUM))
    if ((MemSize)OS_TASK_NUM != p_kdb->tdb_array_size) {
        p_kdb->initError = OSEE_TRUE;
        p_kdb->initErrorCode = E_OS_INIT_FAILED;
        return;
    }
#endif /* OS_TASK_NUM */
    if (osEE_check_stack_config() == OSEE_FALSE) {
        p_kdb->initError = OSEE_TRUE;
        p_kdb->initErrorCode = E_OS_INIT_FAILED;
        return;
    }
    if (osEE_check_irq_config() == OSEE_FALSE) {
        p_kdb->initError = OSEE_TRUE;
        p_kdb->initErrorCode = E_OS_INIT_FAILED;
        return;
    }
#if (!defined(OSEE_SINGLECORE))
    if ((OsEE_reg)osEE_get_curr_core_id() >= (OsEE_reg)OS_CORE_NUM) {
        p_kdb->initError = OSEE_TRUE;
        p_kdb->initErrorCode = E_OS_INIT_FAILED;
    }
#endif /* !OSEE_SINGLECORE */
}

FUNC(void, OS_CODE) osEE_StartOS_get_real_mode
(
  VAR(AppModeType, AUTOMATIC) reqMode
)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
    AppModeType finalMode = reqMode;
    OsEE_bool conflict = OSEE_FALSE;

    if ((p_kdb == NULL) || (p_ccb == NULL)) {
        return;
    }

    if (reqMode == DONOTCARE) {
        finalMode = (p_kdb->activeAppMode != INVALID_APPMODE)
                      ? p_kdb->activeAppMode
                      : (AppModeType)OSDEFAULTAPPMODE;
    }

    if (finalMode >= (AppModeType)APP_MODE_NUM) {
        osEE_record_start_error(E_OS_VALUE, OSEE_TRUE);
        return;
    }

#if (!defined(OSEE_SINGLECORE))
    if (osEE_get_curr_core_id() == OS_CORE_ID_MASTER) {
        if ((p_kdb->activeAppMode != INVALID_APPMODE) &&
            (p_kdb->activeAppMode != finalMode)) {
            conflict = OSEE_TRUE;
        } else {
            p_kdb->activeAppMode = finalMode;
            p_ccb->app_mode = finalMode;
        }
    } else {
        if ((p_kdb->activeAppMode == INVALID_APPMODE) ||
            (finalMode != p_kdb->activeAppMode)) {
            conflict = OSEE_TRUE;
        } else {
            p_ccb->app_mode = finalMode;
        }
    }
#else
    p_kdb->activeAppMode = finalMode;
    p_ccb->app_mode = finalMode;
#endif /* !OSEE_SINGLECORE */

    if (conflict == OSEE_TRUE) {
        osEE_record_start_error(E_OS_VALUE, OSEE_TRUE);
    }
}

FUNC(void, OS_CODE) osEE_autostart_all(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;

    if ((p_kdb == NULL) || (p_cdb == NULL) || (p_ccb == NULL)) {
        return;
    }
    if ((p_kdb->activeAppMode == INVALID_APPMODE) ||
        (p_kdb->activeAppMode >= (AppModeType)APP_MODE_NUM)) {
        return;
    }

#if (defined(OSEE_HAS_AUTOSTART_TRIGGER))
    if ((p_cdb->p_autostart_trigger_array != NULL) &&
        ((p_cdb->autostart_trigger_array_size == 0U) ||
         ((MemSize)p_kdb->activeAppMode <
          p_cdb->autostart_trigger_array_size))) {
        CONSTP2VAR(OsEE_autostart_trigger, AUTOMATIC, OS_APPL_DATA)
          p_auto_triggers =
            &(*p_cdb->p_autostart_trigger_array)[p_kdb->activeAppMode];
        MemSize i;

        if (p_auto_triggers->p_trigger_ptr_array == NULL) {
            return;
        }
        for (i = 0U; i < p_auto_triggers->trigger_array_size; ++i) {
            CONSTP2VAR(OsEE_autostart_trigger_info, AUTOMATIC, OS_APPL_DATA)
              p_info = &(*p_auto_triggers->p_trigger_ptr_array)[i];
            OsEE_TriggerDB *p_trigger_db = p_info->p_trigger_db;
            StatusType ev = E_OK;

            if (p_trigger_db == NULL) {
                continue;
            }
#if (defined(OSEE_COUNTER_TRIGGER_TYPES))
            if (p_trigger_db->type == OSEE_TRIGGER_SCHEDULE_TABLE) {
#if (defined(OSEE_HAS_SCHEDULE_TABLES))
                ev = osEE_start_schedule_table_rel(
                    (ScheduleTableType)p_trigger_db->id, p_info->increment);
#endif /* OSEE_HAS_SCHEDULE_TABLES */
            } else
#endif /* OSEE_COUNTER_TRIGGER_TYPES */
            {
#if (defined(OSEE_HAS_ALARMS))
                if (p_trigger_db->p_counter_db != NULL) {
                    ev = osEE_alarm_set_rel(
                        p_trigger_db->p_counter_db,
                        (P2VAR(OsEE_AlarmDB, AUTOMATIC, OS_APPL_DATA))
                          p_trigger_db,
                        p_info->increment, p_info->cycle);
                }
#endif /* OSEE_HAS_ALARMS */
            }
            if (ev != E_OK) {
                osEE_record_start_error(ev, OSEE_TRUE);
                return;
            }
        }
    }
#endif /* OSEE_HAS_AUTOSTART_TRIGGER */

#if (defined(OSEE_HAS_AUTOSTART_TASK))
    if ((p_cdb->p_autostart_tdb_array != NULL) &&
        ((p_cdb->autostart_tdb_array_size == 0U) ||
         ((MemSize)p_kdb->activeAppMode <
          p_cdb->autostart_tdb_array_size))) {
        CONSTP2VAR(OsEE_autostart_tdb, AUTOMATIC, OS_APPL_DATA)
          p_auto_tdb =
            &(*p_cdb->p_autostart_tdb_array)[p_kdb->activeAppMode];
#if (!defined(OSEE_ALLOW_TASK_MIGRATION))
        P2VAR(OsEE_RQ, AUTOMATIC, OS_APPL_DATA) p_rq = &p_ccb->rq;
        P2VAR(OsEE_SN *, AUTOMATIC, OS_APPL_DATA) pp_free_sn =
          &p_ccb->p_free_sn;
#else
        P2VAR(OsEE_KCB, AUTOMATIC, OS_APPL_DATA) p_kcb = p_kdb->p_kcb;
        P2VAR(OsEE_RQ, AUTOMATIC, OS_APPL_DATA) p_rq =
          (p_kcb != NULL) ? &p_kcb->rq : NULL;
        P2VAR(OsEE_SN *, AUTOMATIC, OS_APPL_DATA) pp_free_sn =
          (p_kcb != NULL) ? &p_kcb->p_free_sn : NULL;
#endif /* !OSEE_ALLOW_TASK_MIGRATION */
        MemSize i;

        if ((p_auto_tdb->p_tdb_ptr_array == NULL) ||
            (p_rq == NULL) || (pp_free_sn == NULL)) {
            return;
        }
        osEE_lock_core(p_cdb);
        for (i = 0U; i < p_auto_tdb->tdb_array_size; ++i) {
            OsEE_TDB *p_tdb = (*p_auto_tdb->p_tdb_ptr_array)[i];
            OsEE_SN *p_sn;

            if ((p_tdb == NULL) || (p_tdb->p_tcb == NULL) ||
                (*pp_free_sn == NULL)) {
                osEE_unlock_core(p_cdb);
                osEE_record_start_error(E_OS_LIMIT, OSEE_TRUE);
                return;
            }
            ++p_tdb->p_tcb->current_num_of_act;
            p_tdb->p_tcb->status = OSEE_TASK_READY;
            p_sn = osEE_sn_alloc(pp_free_sn);
            (void)osEE_scheduler_rq_insert(p_rq, p_sn, p_tdb);
        }
        osEE_unlock_core(p_cdb);
    }
#endif /* OSEE_HAS_AUTOSTART_TASK */
}

/*==============================================================================
 * StartOS five-state flow
 *============================================================================*/

FUNC(StatusType, OS_CODE) osEE_StartOS
(
  VAR(AppModeType, AUTOMATIC) Mode
)
{
    VAR(StatusType, AUTOMATIC) ev = E_OK;
    CONSTP2VAR(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb = osEE_get_kernel();
    CONSTP2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb = osEE_get_curr_core();
    CONSTP2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb =
      (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
    VAR(OsEE_TDB *, AUTOMATIC) p_idle_tdb = NULL;
    CONST(CoreIdType, AUTOMATIC) core_id = osEE_get_curr_core_id();
    CONST(CoreMaskType, AUTOMATIC) core_mask = osEE_core_mask_of(core_id);
    VAR(OsEE_reg, AUTOMATIC) flags;

    if ((p_kdb == NULL) || (p_cdb == NULL) || (p_ccb == NULL)) {
        return E_OS_SYS_INIT;
    }

    flags = osEE_begin_primitive();

    /* 1. Only INITIALIZED can enter STARTING (once per core). */
    if ((core_mask == (CoreMaskType)0U) ||
        (p_ccb->coreState != OS_STATE_INITIALIZED) ||
        ((p_kdb->osState != OS_STATE_INITIALIZED) &&
         (p_kdb->osState != OS_STATE_STARTING))) {
        ev = E_OS_STATE;
        p_ccb->last_error = ev;
        osEE_set_service_id(p_ccb, OSServiceId_StartOS);
        osEE_call_error_hook(p_ccb, ev);
        osEE_ForceShutdown(ev);
        osEE_end_primitive(flags);
        osEE_hal_disableIRQ();
        return ev;
    }

    /* 2. Enter STARTING and record the participating core. */
    p_kdb->osState = OS_STATE_STARTING;
    p_ccb->coreState = OS_STATE_STARTING;
    p_ccb->os_status = OSEE_KERNEL_STARTING;
    p_ccb->app_mode = Mode;
    p_ccb->last_error = E_OK;
    p_kdb->initError = OSEE_FALSE;
    p_kdb->initErrorCode = E_OK;
    if ((p_kdb->ar_core_mask & core_mask) == (CoreMaskType)0U) {
        p_kdb->ar_core_mask |= core_mask;
#if (defined(OSEE_SINGLECORE))
        if (p_kdb->ar_num_core_started < (CoreNumType)OS_CORE_NUM) {
#else
        if (p_kdb->ar_num_core_started <
            ((p_kdb->core_num != (CoreNumType)0U)
                 ? p_kdb->core_num
                 : (CoreNumType)OS_CORE_NUM)) {
#endif /* OSEE_SINGLECORE */
            ++p_kdb->ar_num_core_started;
        }
    }
#if (!defined(OSEE_SINGLECORE))
    if (p_kdb->p_kcb != NULL) {
        OsEE_KCB *p_kcb = p_kdb->p_kcb;

        if ((p_kcb->ar_core_mask & core_mask) == (CoreMaskType)0U) {
            p_kcb->ar_core_mask |= core_mask;
            if (p_kcb->ar_num_core_started <
                ((p_kdb->core_num != (CoreNumType)0U)
                     ? p_kdb->core_num
                     : (CoreNumType)OS_CORE_NUM)) {
                ++p_kcb->ar_num_core_started;
            }
        }
    }
#endif /* !OSEE_SINGLECORE */
    p_idle_tdb = osEE_find_idle_tdb(p_cdb, p_kdb);
    if (p_idle_tdb != NULL) {
        p_ccb->p_curr = p_idle_tdb;
    }

    /* 3. Pre-start configuration checks. */
    osEE_StartOS_checks();

#if (!defined(OSEE_SINGLECORE))
    /* 5. Barrier 1: all cores finished local data initialization. */
    osEE_sync_cores(&p_kdb->start_barrier_1);
#endif /* !OSEE_SINGLECORE */

    /* 6..9. Master-only global initialisation. */
    if (core_id == OS_CORE_ID_MASTER) {
        OsEE_bool cpu_ok = osEE_cpu_startos();

        if (cpu_ok != OSEE_TRUE) {
            osEE_record_start_error(E_OS_SYS_INIT, OSEE_FALSE);
        } else if (p_kdb->initError == OSEE_FALSE) {
            osEE_StartOS_get_real_mode(Mode);
            if ((p_kdb->initError == OSEE_FALSE) &&
                (p_kdb->activeAppMode != INVALID_APPMODE)) {
                osEE_call_startup_hook(p_ccb);
#if defined(OSEE_HAS_PROTECTION_API)
                osEE_app_startup_all();
#endif /* OSEE_HAS_PROTECTION_API */
                if ((p_kdb->osState != OS_STATE_SHUTDOWN) &&
                    (p_ccb->coreState != OS_STATE_SHUTDOWN) &&
                    (p_kdb->initError == OSEE_FALSE)) {
                    osEE_autostart_all();
                }
            }
        }
    }

#if (!defined(OSEE_SINGLECORE))
    /* 10. Barrier 2: master finished StartupHook/autostart. */
    osEE_sync_cores(&p_kdb->start_barrier_2);
    if (core_id != OS_CORE_ID_MASTER) {
        osEE_StartOS_get_real_mode(Mode);
    }
#endif /* !OSEE_SINGLECORE */

    if ((p_kdb->osState == OS_STATE_SHUTDOWN) ||
        (p_ccb->coreState == OS_STATE_SHUTDOWN)) {
        /* StartupHook requested shutdown. */
        osEE_end_primitive(flags);
        osEE_hal_disableIRQ();
        return E_OK;
    }

    /* 11..12. Per-core IOC init and STARTED transition. */
    if (p_kdb->initError == OSEE_FALSE) {
        osEE_ioc_init_core();
        p_ccb->coreState = OS_STATE_STARTED;
        p_ccb->os_status = OSEE_KERNEL_STARTED;
    }

#if (!defined(OSEE_SINGLECORE))
    /* 13. Barrier 3: all cores ready (also flushes startup errors). */
    osEE_sync_cores(&p_kdb->start_barrier_3);
#endif /* !OSEE_SINGLECORE */

    if (p_kdb->initError != OSEE_FALSE) {
        ev = (p_kdb->initErrorCode != E_OK) ? p_kdb->initErrorCode
                                             : E_OS_INIT_FAILED;
        if (p_ccb->last_error == E_OK) {
            p_ccb->last_error = ev;
            osEE_set_service_id(p_ccb, OSServiceId_StartOS);
            osEE_call_error_hook(p_ccb, ev);
        }
        osEE_ForceShutdown(ev);
        osEE_end_primitive(flags);
        osEE_hal_disableIRQ();
        return ev;
    }

    /* 14. Global STARTED and hardware counters (master only). */
    if (core_id == OS_CORE_ID_MASTER) {
        p_kdb->osState = OS_STATE_STARTED;
#if (!defined(OSEE_SINGLECORE))
        osEE_start_hw_counters_once();
#else
        osEE_counter_start_hardware_counters();
#endif /* !OSEE_SINGLECORE */
    }

    /* 15. Start the Idle task and let the scheduler run. */
    osEE_idle_task_init();
    osEE_end_primitive(flags);
    if (p_idle_tdb != NULL) {
        osEE_hal_set_ipl(0U);
        osEE_hal_enableIRQ();
        osEE_idle_task_start(p_idle_tdb);
    }
    return E_OK;
}

/*==============================================================================
 * Shutdown flow and ordered cleanup
 *============================================================================*/

FUNC(void, OS_CODE) osEE_counter_start_hardware_counters(void)
{
    osEE_hal_start_hardware_counter();
}

FUNC(void, OS_CODE) osEE_counter_stop_all(void)
{
    osEE_hal_stop_hardware_counter();
}

FUNC(void, OS_CODE) osEE_alarm_stop_all(void)
{
#if (defined(OSEE_HAS_COUNTERS)) && (defined(OSEE_HAS_ALARMS))
    OsEE_KDB *p_kdb = osEE_get_kernel();
    MemSize i;

    if ((p_kdb == NULL) || (p_kdb->p_alarm_ptr_array == NULL)) {
        return;
    }
    for (i = 0U; i < p_kdb->alarm_array_size; ++i) {
        OsEE_AlarmDB *p_alarm = (*p_kdb->p_alarm_ptr_array)[i];
        OsEE_TriggerDB *p_trigger_db;
        OsEE_TriggerCB *p_trigger_cb;
        OsEE_CounterDB *p_counter_db;

        if (p_alarm == NULL) {
            continue;
        }
        p_trigger_db = osEE_alarm_get_trigger_db(p_alarm);
        if ((p_trigger_db == NULL) || (p_trigger_db->p_trigger_cb == NULL)) {
            continue;
        }
        p_trigger_cb = p_trigger_db->p_trigger_cb;
        if (p_trigger_cb->active == OSEE_FALSE) {
            continue;
        }
        p_counter_db = p_trigger_db->p_counter_db;
        if ((p_counter_db != NULL) && (p_counter_db->p_counter_cb != NULL)) {
            OsEE_CounterCB *p_counter_cb = p_counter_db->p_counter_cb;
            OsEE_TriggerDB *p_cur = p_counter_cb->trigger_queue;
            OsEE_TriggerDB *p_prev = NULL;

            while (p_cur != NULL) {
                OsEE_TriggerDB *p_next =
                  (p_cur->p_trigger_cb != NULL)
                    ? p_cur->p_trigger_cb->p_next
                    : NULL;

                if (p_cur == p_trigger_db) {
                    if (p_prev != NULL) {
                        p_prev->p_trigger_cb->p_next = p_next;
                    } else {
                        p_counter_cb->trigger_queue = p_next;
                    }
                    p_trigger_cb->p_next = NULL;
                    break;
                }
                p_prev = p_cur;
                p_cur = p_next;
            }
        }
        p_trigger_cb->active = OSEE_FALSE;
    }
#endif /* OSEE_HAS_COUNTERS && OSEE_HAS_ALARMS */
}

FUNC(void, OS_CODE) osEE_st_stop_all(void)
{
#if (defined(OSEE_HAS_SCHEDULE_TABLES))
    osEE_schedule_table_stop_all();
#endif /* OSEE_HAS_SCHEDULE_TABLES */
}

FUNC(void, OS_CODE) osEE_terminate_all_tasks(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    MemSize i;

    if ((p_kdb != NULL) && (p_kdb->p_tdb_ptr_array != NULL)) {
        for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
            OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];
            OsEE_TCB *p_tcb;

            if ((p_tdb == NULL) ||
                (p_tdb->task_type == OSEE_TASK_TYPE_IDLE) ||
                (p_tdb->task_type > OSEE_TASK_TYPE_EXTENDED)) {
                continue;
            }
            p_tcb = p_tdb->p_tcb;
            if (p_tcb == NULL) {
                continue;
            }
            p_tcb->current_num_of_act = 0U;
            p_tcb->status = OSEE_TASK_SUSPENDED;
            p_tcb->current_prio = p_tdb->ready_prio;
#if (defined(OSEE_HAS_EVENTS))
            p_tcb->event_mask = 0U;
            p_tcb->wait_mask = 0U;
#endif /* OSEE_HAS_EVENTS */
        }
    }

    if (p_cdb != NULL) {
        OsEE_CCB *p_ccb = p_cdb->p_ccb;

        if (p_ccb != NULL) {
            OsEE_TDB *p_idle = osEE_find_idle_tdb(p_cdb,
                                                  (OsEE_KDB *)p_kdb);

#if (!defined(OSEE_SCHEDULER_GLOBAL))
#if (defined(OSEE_RQ_MULTIQUEUE))
            {
                MemSize q;

                for (q = 0U; q < (MemSize)OSEE_RQ_PRIO_NUM; ++q) {
                    p_ccb->rq.queue[q].p_head = NULL;
                    p_ccb->rq.queue[q].p_tail = NULL;
                }
                p_ccb->rq.mask = (OsEE_rq_mask)0U;
            }
#else
            p_ccb->rq = NULL;
#endif /* OSEE_RQ_MULTIQUEUE */
#endif /* !OSEE_SCHEDULER_GLOBAL */
            p_ccb->p_stk_sn = NULL;
            if (p_idle != NULL) {
                p_ccb->p_curr = p_idle;
            }
        }
    }
#if (defined(OSEE_SCHEDULER_GLOBAL))
    if ((p_kdb != NULL) && (p_kdb->p_kcb != NULL)) {
        p_kdb->p_kcb->rq = NULL;
    }
#endif /* OSEE_SCHEDULER_GLOBAL */
}

FUNC(void, OS_CODE) osEE_release_all_resources(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    MemSize i;

    if (p_kdb == NULL) {
        return;
    }

#if (defined(OSEE_HAS_MUTEX))
    if (p_kdb->p_tdb_ptr_array != NULL) {
        for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
            OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];

            if ((p_tdb != NULL) && (p_tdb->p_tcb != NULL)) {
                p_tdb->p_tcb->p_first_mtx = NULL;
            }
        }
    }
#endif /* OSEE_HAS_MUTEX */

#if (defined(OSEE_HAS_RESOURCES))
    if (p_kdb->p_res_ptr_array != NULL) {
        for (i = 0U; i < p_kdb->res_array_size; ++i) {
            OsEE_MDB *p_mdb = (*p_kdb->p_res_ptr_array)[i];
            OsEE_MCB *p_mcb;

            if ((p_mdb == NULL) || (p_mdb->p_mcb == NULL)) {
                continue;
            }
            p_mcb = p_mdb->p_mcb;
            p_mcb->p_next = NULL;
            p_mcb->prev_prio = 0U;
#if (defined(OSEE_HAS_CHECKS))
            p_mcb->locked = OSEE_FALSE;
#endif /* OSEE_HAS_CHECKS */
#if (!defined(OSEE_SINGLECORE))
            p_mcb->mtx_owner = INVALID_TASK;
#endif /* !OSEE_SINGLECORE */
        }
    }
#endif /* OSEE_HAS_RESOURCES */
}

FUNC(void, OS_CODE) osEE_release_all_spinlocks(void)
{
#if (defined(OSEE_HAS_SPINLOCKS))
    osEE_spinlock_init();
#endif /* OSEE_HAS_SPINLOCKS */
}

FUNC(void, OS_CODE) osEE_ioc_init_core(void)
{
#if (defined(OSEE_HAS_IOC))
    osEE_ioc_init();
#endif /* OSEE_HAS_IOC */
}

FUNC(void, OS_CODE) osEE_shutdown_os_extra
(
  VAR(StatusType, AUTOMATIC) Error
)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();

    /* 1. Stop hardware counters. */
    osEE_counter_stop_all();
    /* 2. Stop all alarms and schedule tables. */
    osEE_alarm_stop_all();
    osEE_st_stop_all();
    /* 3. Terminate all tasks (Idle excluded). */
    osEE_terminate_all_tasks();
    /* 4. Release all resources and spinlocks. */
    osEE_release_all_resources();
    osEE_release_all_spinlocks();
    /* 5. OS-Application shutdown hooks. */
#if defined(OSEE_HAS_PROTECTION_API)
    osEE_app_shutdown_all(Error);
#else
    (void)Error;
#endif /* OSEE_HAS_PROTECTION_API */
    /* 6. Mark this core as shut down. */
#if (!defined(OSEE_SINGLECORE))
    if (p_kdb != NULL) {
        CoreMaskType const core_bit =
            osEE_core_mask_of(osEE_get_curr_core_id());

        osEE_lock_kernel();
        p_kdb->ar_shutdown_mask |= core_bit;
        if (p_kdb->p_kcb != NULL) {
            p_kdb->p_kcb->ar_shutdown_mask |= core_bit;
        }
        osEE_unlock_kernel();
    }
#else
    (void)p_kdb;
#endif /* !OSEE_SINGLECORE */
}

FUNC(void, OS_CODE) osEE_shutdown_barrier_wait(void)
{
#if (!defined(OSEE_SINGLECORE))
    OsEE_KDB *p_kdb = osEE_get_kernel();
    CoreMaskType started;

    if (p_kdb == NULL) {
        return;
    }
    osEE_lock_kernel();
    {
        CoreMaskType const core_bit =
            osEE_core_mask_of(osEE_get_curr_core_id());

        p_kdb->ar_shutdown_mask |= core_bit;
        if (p_kdb->p_kcb != NULL) {
            p_kdb->p_kcb->ar_shutdown_mask |= core_bit;
        }
        started = p_kdb->ar_core_mask;
        if (p_kdb->p_kcb != NULL) {
            started |= p_kdb->p_kcb->ar_core_mask;
        }
        started |= core_bit;
        if (started != (CoreMaskType)0U) {
            p_kdb->shutdown_barrier.wait_mask = started;
        }
    }
    osEE_unlock_kernel();
    osEE_sync_cores(&p_kdb->shutdown_barrier);
#endif /* !OSEE_SINGLECORE */
}

FUNC(void, OS_CODE) osEE_ForceShutdown
(
  VAR(StatusType, AUTOMATIC) Error
)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;

    if ((p_kdb == NULL) || (p_ccb == NULL)) {
        osEE_cpu_shutdown();
        return;
    }

    if ((p_ccb->coreState == OS_STATE_STARTING) ||
        (p_ccb->coreState == OS_STATE_STARTED)) {
        (void)osEE_ShutdownOS(Error);
        return;
    }
    if (p_ccb->coreState == OS_STATE_SHUTDOWN) {
        p_ccb->last_error = Error;
        return;
    }

    osEE_hal_disableIRQ();
    p_kdb->osState = OS_STATE_SHUTDOWN;
    p_ccb->coreState = OS_STATE_SHUTDOWN;
    p_ccb->os_status = OSEE_KERNEL_SHUTDOWN;
    p_ccb->last_error = Error;
    osEE_cpu_shutdown();
}

FUNC(StatusType, OS_CODE) osEE_ShutdownOS
(
  VAR(StatusType, AUTOMATIC) Error
)
{
    VAR(StatusType, AUTOMATIC) ev = E_OK;
    CONSTP2VAR(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb = osEE_get_kernel();
    CONSTP2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb = osEE_get_curr_core();
    CONSTP2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb =
      (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
    VAR(OsEE_reg, AUTOMATIC) flags;

    if ((p_kdb == NULL) || (p_ccb == NULL)) {
        return E_OS_STATE;
    }

    flags = osEE_begin_primitive();

    if ((p_ccb->coreState == OS_STATE_STARTED) ||
        (p_ccb->coreState == OS_STATE_STARTING)) {
        osEE_hal_disable_all_irq();
        p_ccb->coreState = OS_STATE_SHUTDOWN;
        p_ccb->os_status = OSEE_KERNEL_SHUTDOWN;
        p_ccb->last_error = Error;
        p_kdb->osState = OS_STATE_SHUTDOWN;

        osEE_shutdown_os_extra(Error);
        osEE_call_shutdown_hook(p_ccb, Error);

#if (!defined(OSEE_SINGLECORE))
        osEE_shutdown_barrier_wait();
#endif /* !OSEE_SINGLECORE */

        osEE_cpu_shutdown();
        osEE_end_primitive(flags);
        osEE_hal_disable_all_irq();
        return ev;
    }

    ev = E_OS_STATE;
    p_ccb->last_error = ev;
    osEE_set_service_id(p_ccb, OSServiceId_ShutdownOS);
    osEE_call_error_hook(p_ccb, ev);
    osEE_end_primitive(flags);
    return ev;
}

/*==============================================================================
 * Idle management (ControlIdle + Idle task low-power loop)
 *============================================================================*/

FUNC(Std_ReturnType, OS_CODE) ControlIdle
(
  VAR(IdleModeType, AUTOMATIC) IdleMode
)
{
    CONSTP2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb = osEE_get_curr_core();
    CONSTP2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb =
      (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
    VAR(StatusType, AUTOMATIC) ev = E_OK;

    if (p_ccb == NULL) {
        return (Std_ReturnType)E_OS_CALLEVEL;
    }
    if (p_ccb->os_context != OSEE_TASK_CTX) {
        ev = E_OS_CALLEVEL;
    } else {
        switch (IdleMode) {
        case IDLE_CPU_HALT:
            p_ccb->idle_halt_enable = OSEE_TRUE;
            break;
        case IDLE_NO_HALT:
            p_ccb->idle_halt_enable = OSEE_FALSE;
            break;
        default:
            ev = E_OS_VALUE;
            break;
        }
    }

    if (ev != E_OK) {
        p_ccb->last_error = ev;
        osEE_set_service_id(p_ccb, OSServiceId_ControlIdle);
        osEE_call_error_hook(p_ccb, ev);
    }
    return (Std_ReturnType)ev;
}

FUNC(void, OS_CODE) osEE_idle_task_func(void)
{
    CONSTP2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb = osEE_get_curr_core();
    CONSTP2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb =
      (p_cdb != NULL) ? p_cdb->p_ccb : NULL;

    if ((p_cdb == NULL) || (p_ccb == NULL)) {
        return;
    }

    for (;;) {
        if (p_ccb->coreState == OS_STATE_SHUTDOWN) {
            break;
        }
        osEE_idle_wdg_feed();
        if (p_ccb->idle_halt_enable != OSEE_FALSE) {
            osEE_hal_sleep();
        } else {
            osEE_hal_nop();
        }
#if (!defined(OSEE_SINGLECORE))
        osEE_do_action_async();
#endif /* !OSEE_SINGLECORE */
#if (defined(OSEE_HAS_IDLEHOOK)) || (defined(OSEE_API_DYNAMIC))
        if (p_cdb->p_idle_hook != NULL) {
            p_cdb->p_idle_hook();
        }
#endif /* OSEE_HAS_IDLEHOOK || OSEE_API_DYNAMIC */
        (void)osEE_scheduler_task_preemption_point(osEE_get_kernel(), p_cdb);
    }

    if ((p_cdb->p_idle_task != NULL) &&
        (p_cdb->p_idle_task->hdb.p_sdb != NULL) &&
        (p_cdb->p_idle_task->hdb.p_scb != NULL)) {
        osEE_idle_task_terminate(p_cdb->p_idle_task);
    }
}

/*==============================================================================
 * Public wrapper layer entry points
 *============================================================================*/

FUNC(StatusType, OS_CODE) osEE_oo_StartAndDownStartOS
(
  VAR(AppModeType, AUTOMATIC) Mode
)
{
    return StartOS(Mode);
}

FUNC(StatusType, OS_CODE) osEE_oo_StartAndDownShutdownOS
(
  VAR(StatusType, AUTOMATIC) Error
)
{
    return ShutdownOS(Error);
}

FUNC(AppModeType, OS_CODE) osEE_oo_StartAndDownGetActiveApplicationMode
(
  void
)
{
    return GetActiveApplicationMode();
}
