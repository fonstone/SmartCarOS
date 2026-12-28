/**
 * @file    ee_oo_multicore.c
 * @brief   多核启动/关机、主从核协调、三屏障配合与跨核动作触发。
 */

#include "ee_oo_multicore.h"

#if (!defined(OSEE_SINGLECORE))

#include "ee_hal_internal.h"
#include "ee_internal.h"
#include "ee_oo_rpc.h"

#undef StartCore

#define OSEE_MC_SHUTDOWN_SIGNAL     ((uint8_t)1U)

static OsEE_CoreStateType osEE_core_state[OS_CORE_MAX_NUM];
static StatusType osEE_core_shutdown_error[OS_CORE_MAX_NUM];
static volatile boolean osEE_async_busy[OS_CORE_MAX_NUM];
static CoreMaskType osEE_non_ar_core_mask_fallback;

#if defined(__GNUC__)
#define OSEE_MC_WEAK    __attribute__((weak))
#else
#define OSEE_MC_WEAK
#endif

static CoreMaskType osEE_mc_core_mask(CoreIdType core_id)
{
    if ((OsEE_reg)core_id >= (OsEE_reg)(sizeof(CoreMaskType) * 8U)) {
        return (CoreMaskType)0U;
    }
    return (CoreMaskType)((CoreMaskType)1U << core_id);
}

static CoreNumType osEE_mc_core_num(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();

    if (p_kdb != NULL) {
        if ((p_kdb->core_num != (CoreNumType)0U) &&
            (p_kdb->core_num <= (CoreNumType)OS_CORE_MAX_NUM)) {
            return p_kdb->core_num;
        }
        if (p_kdb->core_num > (CoreNumType)OS_CORE_MAX_NUM) {
            return (CoreNumType)OS_CORE_MAX_NUM;
        }
    }
    return (CoreNumType)OS_CORE_NUM;
}

static OsEE_KCB *osEE_mc_kcb(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();

    return (p_kdb != NULL) ? p_kdb->p_kcb : NULL;
}

static OsEE_CCB *osEE_mc_ccb(CoreIdType core)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_CDB *p_cdb;

    if (core >= (CoreIdType)OS_CORE_MAX_NUM) {
        return NULL;
    }
    if ((p_kdb != NULL) && (p_kdb->p_ccb_table[core] != NULL)) {
        return p_kdb->p_ccb_table[core];
    }
    p_cdb = osEE_get_core(core);
    return (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
}

static void osEE_mc_set_core_masks(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_KCB *p_kcb = osEE_mc_kcb();
    CoreMaskType const master_bit = osEE_mc_core_mask(OS_CORE_ID_MASTER);

    if (p_kcb != NULL) {
        p_kcb->ar_core_mask = master_bit;
        p_kcb->not_ar_core_mask = (CoreMaskType)0U;
        p_kcb->ar_shutdown_mask = (CoreMaskType)0U;
        p_kcb->ar_num_core_started =
            (master_bit != (CoreMaskType)0U) ? (CoreNumType)1U
                                             : (CoreNumType)0U;
        p_kcb->init_error = E_OK;
        p_kcb->global_shutdown_flag = FALSE;
    }
    if (p_kdb != NULL) {
        p_kdb->ar_core_mask = master_bit;
        p_kdb->ar_shutdown_mask = (CoreMaskType)0U;
        p_kdb->ar_num_core_started =
            (master_bit != (CoreMaskType)0U) ? (CoreNumType)1U
                                             : (CoreNumType)0U;
    }
    osEE_non_ar_core_mask_fallback = (CoreMaskType)0U;
}

/* Weak legacy hooks; real SoC ports override osEE_hal_* / these symbols. */
OSEE_MC_WEAK OsEE_bool osEE_mc_hal_start_core(CoreIdType core_id)
{
    return osEE_hal_start_core(core_id);
}

OSEE_MC_WEAK void osEE_mc_hal_signal_core(CoreIdType core_id, uint8_t reason)
{
    (void)core_id;
    (void)reason;
}

OSEE_MC_WEAK void osEE_mc_hal_shutdown(void)
{
    /* Target board stops this core / peripheral clocks here. */
}

void osEE_multicore_ccb_init(OsEE_CCB *p_ccb)
{
    uint8_t i;

    if (p_ccb == NULL) {
        return;
    }
    osEE_hal_spin_init_lock(&p_ccb->core_lock);
    p_ccb->action_async_queue.head = 0U;
    p_ccb->action_async_queue.tail = 0U;
    p_ccb->action_async_queue.count = 0U;
    osEE_hal_spin_init_lock(&p_ccb->action_async_queue.lock);
    p_ccb->rpc_queue.head = 0U;
    p_ccb->rpc_queue.tail = 0U;
    p_ccb->rpc_queue.count = 0U;
    osEE_hal_spin_init_lock(&p_ccb->rpc_queue.lock);
    for (i = 0U; i < (uint8_t)OS_RPC_QUEUE_DEPTH; ++i) {
        p_ccb->rpc_queue.buf[i].service = RPC_SVC_ACTIVATE_TASK;
        p_ccb->rpc_queue.buf[i].param1 = 0U;
        p_ccb->rpc_queue.buf[i].param2 = 0U;
        p_ccb->rpc_queue.buf[i].result = E_NOT_OK;
        p_ccb->rpc_queue.buf[i].completed = FALSE;
        p_ccb->rpc_queue.buf[i].out_value = 0U;
        p_ccb->rpc_queue.buf[i].used = 0U;
    }
    for (i = 0U; i < (uint8_t)OS_ACTION_QUEUE_DEPTH; ++i) {
        p_ccb->action_async_queue.buf[i].type = ACTION_ACTIVATE_TASK;
        p_ccb->action_async_queue.buf[i].param1 = 0U;
        p_ccb->action_async_queue.buf[i].param2 = 0U;
    }
}

void osEE_multicore_bind_cores(void)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_KCB *p_kcb = osEE_mc_kcb();
    CoreNumType core_num;
    CoreIdType core;

    if (p_kdb == NULL) {
        return;
    }
    core_num = osEE_mc_core_num();
    if (core_num > (CoreNumType)OS_CORE_MAX_NUM) {
        core_num = (CoreNumType)OS_CORE_MAX_NUM;
    }
    p_kdb->core_num = core_num;

    for (core = 0U; core < (CoreIdType)core_num; ++core) {
        OsEE_CCB *p_ccb = p_kdb->p_ccb_table[core];
        OsEE_CDB *p_cdb = NULL;
        CoreMaskType const bit = osEE_mc_core_mask(core);

        if (p_ccb != NULL) {
            p_cdb = (OsEE_CDB *)p_ccb->p_cdb;
        }
        if (p_cdb == NULL) {
            p_cdb = osEE_get_core(core);
            if ((p_cdb != NULL) && (p_cdb->p_ccb != NULL)) {
                p_ccb = p_cdb->p_ccb;
            }
        }
        if ((p_cdb == NULL) || (p_ccb == NULL)) {
            continue;
        }
        p_cdb->p_ccb = p_ccb;
        p_ccb->p_cdb = p_cdb;
        p_kdb->p_ccb_table[core] = p_ccb;
        p_cdb->core_id = core;
        p_ccb->core_id = core;
        p_ccb->is_autosar_core =
            ((p_kcb != NULL) &&
             ((p_kcb->not_ar_core_mask & bit) != (CoreMaskType)0U))
                ? FALSE : TRUE;
    }
}

void osEE_multicore_init(void)
{
    CoreIdType core;
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_KCB *p_kcb = osEE_mc_kcb();
    CoreNumType core_num;

    for (core = 0U; core < (CoreIdType)OS_CORE_MAX_NUM; ++core) {
        osEE_core_state[core] = OSEE_CORE_OFF;
        osEE_core_shutdown_error[core] = E_OK;
        osEE_async_busy[core] = FALSE;
    }
    osEE_core_state[OS_CORE_ID_MASTER] = OSEE_CORE_STARTED;
    if (p_kdb != NULL) {
        if (p_kdb->core_num == (CoreNumType)0U) {
            p_kdb->core_num = (CoreNumType)OS_CORE_NUM;
        }
        if (p_kdb->core_num > (CoreNumType)OS_CORE_MAX_NUM) {
            p_kdb->core_num = (CoreNumType)OS_CORE_MAX_NUM;
        }
    }
    if (p_kcb != NULL) {
        osEE_hal_spin_init_lock(&p_kcb->lock);
    }
    if (p_kdb != NULL) {
        osEE_hal_spin_init_lock(&p_kdb->p_lock);
    }
    osEE_mc_set_core_masks();
    osEE_multicore_bind_cores();
    core_num = osEE_mc_core_num();
    for (core = 0U; core < (CoreIdType)core_num; ++core) {
        OsEE_CCB *p_ccb = osEE_mc_ccb(core);

        if (p_ccb != NULL) {
            osEE_multicore_ccb_init(p_ccb);
        }
    }
}

FUNC(StatusType, OS_CODE)
  StartCore
(
  VAR(CoreIdType, AUTOMATIC) CoreID,
  P2VAR(StatusType, AUTOMATIC, OS_APPL_DATA) Status
)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_KCB *p_kcb = osEE_mc_kcb();
    CoreMaskType core_mask;
    CoreNumType core_num = osEE_mc_core_num();
    StatusType ret = E_OK;

    if (osEE_get_curr_core_id() != OS_CORE_ID_MASTER) {
        ret = E_OS_ACCESS;
    } else if ((CoreID >= (CoreIdType)core_num) ||
               (CoreID >= (CoreIdType)OS_CORE_MAX_NUM) ||
               (core_num == (CoreNumType)0U)) {
        ret = E_OS_ID;
    } else {
        core_mask = osEE_mc_core_mask(CoreID);
        if (((p_kcb != NULL) &&
             (p_kcb->global_shutdown_flag != FALSE)) ||
            ((p_kdb != NULL) &&
             ((p_kdb->ar_core_mask & core_mask) != (CoreMaskType)0U)) ||
            ((p_kcb != NULL) &&
             ((p_kcb->ar_core_mask & core_mask) != (CoreMaskType)0U)) ||
            ((p_kcb != NULL) &&
             ((p_kcb->not_ar_core_mask & core_mask) != (CoreMaskType)0U)) ||
            ((p_kcb == NULL) &&
             ((osEE_non_ar_core_mask_fallback & core_mask) !=
              (CoreMaskType)0U)) ||
            (osEE_core_state[CoreID] != OSEE_CORE_OFF)) {
            ret = E_OS_STATE;
        } else {
            osEE_core_state[CoreID] = OSEE_CORE_STARTING;
            if (osEE_mc_hal_start_core(CoreID) == OSEE_FALSE) {
                osEE_core_state[CoreID] = OSEE_CORE_OFF;
                ret = E_OS_CORE;
            } else {
                osEE_core_state[CoreID] = OSEE_CORE_STARTED;
                if ((p_kdb != NULL) &&
                    ((p_kdb->ar_core_mask & core_mask) ==
                     (CoreMaskType)0U)) {
                    p_kdb->ar_core_mask |= core_mask;
                    if (p_kdb->ar_num_core_started < core_num) {
                        ++p_kdb->ar_num_core_started;
                    }
                }
                if ((p_kcb != NULL) &&
                    ((p_kcb->ar_core_mask & core_mask) ==
                     (CoreMaskType)0U)) {
                    p_kcb->ar_core_mask |= core_mask;
                    if (p_kcb->ar_num_core_started < core_num) {
                        ++p_kcb->ar_num_core_started;
                    }
                }
                ret = E_OK;
            }
        }
    }
    if (Status != NULL) {
        *Status = ret;
    }
    return ret;
}

FUNC(StatusType, OS_CODE)
  StartCoreSingle
(
  VAR(CoreIdType, AUTOMATIC) CoreID
)
{
    return StartCore(CoreID, NULL);
}

FUNC(StatusType, OS_CODE)
  StartNonAutosarCore
(
  VAR(CoreIdType, AUTOMATIC) CoreID
)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_KCB *p_kcb = osEE_mc_kcb();
    CoreMaskType core_mask;
    CoreNumType core_num = osEE_mc_core_num();

    if (osEE_get_curr_core_id() != OS_CORE_ID_MASTER) {
        return E_OS_ACCESS;
    }
    if ((CoreID >= (CoreIdType)core_num) ||
        (CoreID >= (CoreIdType)OS_CORE_MAX_NUM) ||
        (core_num == (CoreNumType)0U)) {
        return E_OS_ID;
    }
    core_mask = osEE_mc_core_mask(CoreID);
    if (((p_kcb != NULL) &&
         (((p_kcb->ar_core_mask & core_mask) != (CoreMaskType)0U) ||
          (p_kcb->global_shutdown_flag != FALSE) ||
          ((p_kcb->not_ar_core_mask & core_mask) != (CoreMaskType)0U))) ||
        ((p_kdb != NULL) &&
         ((p_kdb->ar_core_mask & core_mask) != (CoreMaskType)0U)) ||
        ((p_kcb == NULL) &&
         ((osEE_non_ar_core_mask_fallback & core_mask) !=
          (CoreMaskType)0U)) ||
        (osEE_core_state[CoreID] != OSEE_CORE_OFF)) {
        return E_OS_STATE;
    }

    osEE_core_state[CoreID] = OSEE_CORE_STARTING;
    if (osEE_mc_hal_start_core(CoreID) == OSEE_FALSE) {
        osEE_core_state[CoreID] = OSEE_CORE_OFF;
        return E_OS_CORE;
    }
    osEE_core_state[CoreID] = OSEE_CORE_STARTED;
    if (p_kcb != NULL) {
        p_kcb->not_ar_core_mask |= core_mask;
    } else {
        osEE_non_ar_core_mask_fallback |= core_mask;
    }
    {
        OsEE_CCB *p_ccb = osEE_mc_ccb(CoreID);

        if (p_ccb != NULL) {
            p_ccb->is_autosar_core = FALSE;
        }
    }
    return E_OK;
}

FUNC(uint8_t, OS_CODE)
  GetNumberOfActivatedCores
(
  void
)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_KCB *p_kcb = osEE_mc_kcb();

    if (p_kcb != NULL) {
        return (uint8_t)p_kcb->ar_num_core_started;
    }
    if (p_kdb != NULL) {
        return (uint8_t)p_kdb->ar_num_core_started;
    }
    return 0U;
}

FUNC(void, OS_CODE)
  ShutdownAllCores
(
  VAR(StatusType, AUTOMATIC) Error
)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_KCB *p_kcb = osEE_mc_kcb();
    CoreMaskType started_mask =
        osEE_mc_core_mask(OS_CORE_ID_MASTER);
    CoreIdType core;
    CoreNumType core_num = osEE_mc_core_num();

    if (osEE_get_curr_core_id() != OS_CORE_ID_MASTER) {
        (void)osEE_ShutdownOS(Error);
        return;
    }

    if (p_kcb != NULL) {
        p_kcb->global_shutdown_flag = TRUE;
        p_kcb->init_error = Error;
        started_mask |= p_kcb->ar_core_mask;
    }
    if (p_kdb != NULL) {
        started_mask |= p_kdb->ar_core_mask;
        p_kdb->initErrorCode = Error;
        osEE_lock_kernel();
        p_kdb->shutdown_barrier.enter_mask = (CoreMaskType)0U;
        p_kdb->shutdown_barrier.exit_mask = (CoreMaskType)0U;
        p_kdb->shutdown_barrier.wait_mask = started_mask;
        osEE_unlock_kernel();
    }
    if (core_num > (CoreNumType)OS_CORE_MAX_NUM) {
        core_num = (CoreNumType)OS_CORE_MAX_NUM;
    }

    for (core = 0U; core < (CoreIdType)core_num; ++core) {
        CoreMaskType const bit = osEE_mc_core_mask(core);

        if ((core == OS_CORE_ID_MASTER) ||
            ((started_mask & bit) == (CoreMaskType)0U)) {
            continue;
        }
        osEE_hal_set_shutdown_error(core, Error);
        osEE_hal_signal_core_shutdown_os(core);
        osEE_mc_hal_signal_core(core, OSEE_MC_SHUTDOWN_SIGNAL);
        osEE_core_state[core] = OSEE_CORE_SHUTDOWN;
    }

    (void)osEE_ShutdownOS(Error);

    for (core = 0U; core < (CoreIdType)OS_CORE_MAX_NUM; ++core) {
        if (osEE_core_state[core] != OSEE_CORE_OFF) {
            osEE_core_state[core] = OSEE_CORE_SHUTDOWN;
        }
    }
    if (p_kcb != NULL) {
        p_kcb->ar_num_core_started = (CoreNumType)0U;
    }
    if (p_kdb != NULL) {
        p_kdb->ar_num_core_started = (CoreNumType)0U;
    }
    osEE_mc_hal_shutdown();
}

OsEE_CoreStateType osEE_multicore_get_state(CoreIdType core_id)
{
    if (core_id >= (CoreIdType)OS_CORE_MAX_NUM) {
        return OSEE_CORE_OFF;
    }
    return osEE_core_state[core_id];
}

StatusType osEE_hal_get_shutdown_error(void)
{
    CoreIdType const core = osEE_get_curr_core_id();

    if (core < (CoreIdType)OS_CORE_MAX_NUM) {
        return osEE_core_shutdown_error[core];
    }
    return E_OK;
}

void osEE_hal_set_shutdown_error(CoreIdType core_id, StatusType error)
{
    if (core_id < (CoreIdType)OS_CORE_MAX_NUM) {
        osEE_core_shutdown_error[core_id] = error;
    }
}

FUNC(void, OS_CODE)
  osEE_shutdown_isr_handler
(
  void
)
{
    StatusType error = osEE_hal_get_shutdown_error();
    OsEE_KCB *p_kcb = osEE_mc_kcb();

    if ((error == E_OK) && (p_kcb != NULL) &&
        (p_kcb->global_shutdown_flag != FALSE)) {
        error = p_kcb->init_error;
    }
    (void)osEE_ShutdownOS(error);
}

void osEE_do_action_async(void)
{
    CoreIdType const core = osEE_get_curr_core_id();
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;

    if (p_ccb == NULL) {
        p_ccb = osEE_mc_ccb(core);
    }
    if ((p_ccb == NULL) || (core >= (CoreIdType)OS_CORE_MAX_NUM) ||
        (osEE_async_busy[core] != FALSE)) {
        return;
    }
    osEE_async_busy[core] = TRUE;
    osEE_rpc_handler_ccb(p_ccb);
    osEE_action_queue_consume(p_ccb);
    osEE_async_busy[core] = FALSE;
}

#endif /* !OSEE_SINGLECORE */
