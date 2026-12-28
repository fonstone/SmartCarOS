/**
 * @file    ee_oo_rpc.c
 * @brief   跨核 RPC（白名单 5 服务）与异步动作环形队列实现。
 */

#include "ee_oo_rpc.h"

#if (!defined(OSEE_SINGLECORE))

#include "ee_internal.h"
#include "ee_oo_multicore.h"

#undef osEE_rpc_handler

static volatile boolean osEE_rpc_handler_busy[OS_CORE_MAX_NUM];

static OsEE_CCB *osEE_rpc_ccb_of_core(CoreIdType core)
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

static OsEE_CDB *osEE_rpc_cdb_of_ccb(OsEE_CCB *p_ccb)
{
    OsEE_CDB *p_cdb;
    CoreIdType core;

    if (p_ccb == NULL) {
        return NULL;
    }
    p_cdb = (OsEE_CDB *)p_ccb->p_cdb;
    if (p_cdb != NULL) {
        return p_cdb;
    }
    if (p_ccb->core_id < (CoreIdType)OS_CORE_MAX_NUM) {
        p_cdb = osEE_get_core(p_ccb->core_id);
        if ((p_cdb != NULL) && (p_cdb->p_ccb == p_ccb)) {
            return p_cdb;
        }
    }
    for (core = 0U; core < (CoreIdType)OS_CORE_MAX_NUM; ++core) {
        p_cdb = osEE_get_core(core);
        if ((p_cdb != NULL) && (p_cdb->p_ccb == p_ccb)) {
            return p_cdb;
        }
    }
    p_cdb = osEE_get_curr_core();
    if ((p_cdb != NULL) && (p_cdb->p_ccb == p_ccb)) {
        return p_cdb;
    }
    return NULL;
}

static CoreNumType osEE_rpc_core_num(void)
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

static OsEE_TDB *osEE_rpc_tdb(TaskType tid)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();

    if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL) ||
        (tid >= (TaskType)p_kdb->tdb_array_size)) {
        return NULL;
    }
    return (*p_kdb->p_tdb_ptr_array)[tid];
}

static StatusType osEE_rpc_activate_task(OsEE_CCB *p_ccb, OsEE_CDB *p_cdb,
                                         TaskType tid)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_TDB *p_tdb = osEE_rpc_tdb(tid);

    (void)p_ccb;
    if ((p_tdb == NULL) || (p_cdb == NULL) ||
        (p_tdb->task_type > OSEE_TASK_TYPE_EXTENDED)) {
        return E_OS_ID;
    }
    return osEE_scheduler_task_activated(p_kdb, p_cdb, p_tdb, OSEE_FALSE);
}

static StatusType osEE_rpc_set_event(OsEE_CCB *p_ccb, OsEE_CDB *p_cdb,
                                     TaskType tid, EventMaskType mask)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_TDB *p_tdb = osEE_rpc_tdb(tid);
    OsEE_TCB *p_tcb;
    OsEE_SN *p_sn = NULL;
    boolean wake = FALSE;
    StatusType ret = E_OK;

    if ((p_tdb == NULL) || (p_cdb == NULL) || (p_tdb->p_tcb == NULL)) {
        return E_OS_ID;
    }
    p_tcb = p_tdb->p_tcb;
    osEE_lock_core(p_cdb);
#if (defined(OSEE_HAS_CHECKS))
    if (p_tdb->task_type != OSEE_TASK_TYPE_EXTENDED) {
        ret = E_OS_ACCESS;
    } else if (p_tcb->status == OSEE_TASK_SUSPENDED) {
        ret = E_OS_STATE;
    } else
#endif
    {
        p_tcb->event_mask |= mask;
        if (((p_tcb->wait_mask & mask) != 0U) &&
            (p_tcb->status == OSEE_TASK_WAITING)) {
            wake = TRUE;
            if ((p_ccb != NULL) && (p_ccb->p_free_sn != NULL)) {
                p_sn = osEE_sn_alloc(&p_ccb->p_free_sn);
            }
        }
    }
    osEE_unlock_core(p_cdb);

    if ((wake != FALSE) && (p_sn != NULL)) {
        p_sn->p_tdb = p_tdb;
        (void)osEE_scheduler_task_unblocked(p_kdb, p_cdb, p_sn);
    } else if ((wake != FALSE) && (ret == E_OK)) {
        ret = E_OS_LIMIT;
    } else {
        /* No wake-up required. */
    }
    return ret;
}

static StatusType osEE_rpc_clear_event(OsEE_CCB *p_ccb, OsEE_CDB *p_cdb,
                                       TaskType tid, EventMaskType mask)
{
    OsEE_TDB *p_tdb = osEE_rpc_tdb(tid);
    StatusType ret = E_OK;

    (void)p_ccb;
    if ((p_tdb == NULL) || (p_cdb == NULL) || (p_tdb->p_tcb == NULL)) {
        return E_OS_ID;
    }
    osEE_lock_core(p_cdb);
#if (defined(OSEE_HAS_CHECKS))
    if (p_tdb->task_type != OSEE_TASK_TYPE_EXTENDED) {
        ret = E_OS_ACCESS;
    } else
#endif
    {
        p_tdb->p_tcb->event_mask &= (EventMaskType)(~mask);
    }
    osEE_unlock_core(p_cdb);
    return ret;
}

static StatusType osEE_rpc_terminate_task(OsEE_CCB *p_ccb, OsEE_CDB *p_cdb,
                                          TaskType tid)
{
    OsEE_TDB *p_tdb = osEE_rpc_tdb(tid);

    (void)p_ccb;
    if ((p_tdb == NULL) || (p_cdb == NULL) || (p_tdb->p_tcb == NULL) ||
        (p_tdb->task_type > OSEE_TASK_TYPE_EXTENDED)) {
        return E_OS_ID;
    }
    osEE_lock_core(p_cdb);
    p_tdb->p_tcb->current_num_of_act = 0U;
    p_tdb->p_tcb->status = OSEE_TASK_SUSPENDED;
    p_tdb->p_tcb->current_prio = p_tdb->ready_prio;
#if (defined(OSEE_HAS_EVENTS))
    p_tdb->p_tcb->event_mask = 0U;
    p_tdb->p_tcb->wait_mask = 0U;
#endif
    osEE_unlock_core(p_cdb);
    return E_OK;
}

static StatusType osEE_rpc_get_task_state(OsEE_CDB *p_cdb, TaskType tid,
                                          uint32_t *p_state)
{
    OsEE_TDB *p_tdb = osEE_rpc_tdb(tid);
    TaskStateType state;

    if ((p_tdb == NULL) || (p_cdb == NULL) || (p_tdb->p_tcb == NULL) ||
        (p_state == NULL)) {
        return E_OS_ID;
    }
    osEE_lock_core(p_cdb);
    switch (p_tdb->p_tcb->status) {
    case OSEE_TASK_SUSPENDED:
        state = SUSPENDED;
        break;
    case OSEE_TASK_READY:
    case OSEE_TASK_READY_STACKED:
        state = READY;
        break;
    case OSEE_TASK_WAITING:
        state = WAITING;
        break;
    case OSEE_TASK_RUNNING:
    case OSEE_TASK_CHAINED:
        state = RUNNING;
        break;
    default:
        state = SUSPENDED;
        break;
    }
    osEE_unlock_core(p_cdb);
    *p_state = (uint32_t)state;
    return E_OK;
}

static StatusType osEE_rpc_execute(OsEE_CCB *p_ccb, OsEE_CDB *p_cdb,
                                   OsEE_RpcRequestType *p_req)
{
    StatusType ret;

    if ((p_ccb == NULL) || (p_req == NULL)) {
        return E_OS_CORE;
    }
    switch (p_req->service) {
    case RPC_SVC_ACTIVATE_TASK:
        ret = osEE_rpc_activate_task(p_ccb, p_cdb, (TaskType)p_req->param1);
        break;
    case RPC_SVC_SET_EVENT:
        ret = osEE_rpc_set_event(p_ccb, p_cdb, (TaskType)p_req->param1,
                                 (EventMaskType)p_req->param2);
        break;
    case RPC_SVC_CLEAR_EVENT:
        ret = osEE_rpc_clear_event(p_ccb, p_cdb, (TaskType)p_req->param1,
                                   (EventMaskType)p_req->param2);
        break;
    case RPC_SVC_TERMINATE_TASK:
        ret = osEE_rpc_terminate_task(p_ccb, p_cdb, (TaskType)p_req->param1);
        break;
    case RPC_SVC_GET_TASK_STATE:
        ret = osEE_rpc_get_task_state(p_cdb, (TaskType)p_req->param1,
                                      &p_req->out_value);
        break;
    default:
        ret = E_OS_SERVICEID;
        break;
    }
    return ret;
}

static StatusType osEE_rpc_enqueue(CoreIdType target_core,
                                   OsEE_RpcServiceId service,
                                   uint32_t param1, uint32_t param2)
{
    OsEE_CCB *p_ccb = osEE_rpc_ccb_of_core(target_core);
    OsEE_RpcQueue_t *p_queue;
    OsEE_RpcRequestType *p_req;

    if (p_ccb == NULL) {
        return E_OS_ID;
    }
    p_queue = &p_ccb->rpc_queue;
    osEE_hal_spin_lock(&p_queue->lock);
    if (p_queue->count >= (uint8_t)OS_RPC_QUEUE_DEPTH) {
        osEE_hal_spin_unlock(&p_queue->lock);
        return E_OS_CORE;
    }
    p_req = &p_queue->buf[p_queue->tail];
    p_req->service = service;
    p_req->param1 = param1;
    p_req->param2 = param2;
    p_req->result = E_NOT_OK;
    p_req->completed = FALSE;
    p_req->out_value = 0U;
    p_req->used = 1U;
    p_queue->tail =
        (uint8_t)((p_queue->tail + 1U) % (uint8_t)OS_RPC_QUEUE_DEPTH);
    ++p_queue->count;
    osEE_hal_spin_unlock(&p_queue->lock);
    osEE_hal_signal_core_rpc(target_core);
    return E_OS_SYS_RPC_REQUEST_PENDING;
}

void osEE_rpc_init(void)
{
    CoreIdType core;
    CoreNumType core_num = osEE_rpc_core_num();

    if (core_num > (CoreNumType)OS_CORE_MAX_NUM) {
        core_num = (CoreNumType)OS_CORE_MAX_NUM;
    }
    for (core = 0U; core < (CoreIdType)core_num; ++core) {
        OsEE_CCB *p_ccb = osEE_rpc_ccb_of_core(core);

        if (p_ccb != NULL) {
            osEE_multicore_ccb_init(p_ccb);
        }
        osEE_rpc_handler_busy[core] = FALSE;
    }
}

StatusType osEE_rpc_request(CoreIdType target_core,
                            OsEE_RpcServiceType service,
                            uint32_t param1, uint32_t param2)
{
    CoreNumType const core_num = osEE_rpc_core_num();

    if ((target_core >= (CoreIdType)core_num) ||
        (target_core >= (CoreIdType)OS_CORE_MAX_NUM)) {
        return E_OS_ID;
    }
    if ((OsEE_reg)service >= (OsEE_reg)RPC_SVC_MAX) {
        return E_OS_VALUE;
    }
    return osEE_rpc_enqueue(target_core, (OsEE_RpcServiceId)service,
                            param1, param2);
}

StatusType osEE_rpc_request_async(CoreIdType target_core,
                                  OsEE_RpcServiceType service,
                                  uint32_t param1, uint32_t param2)
{
    StatusType ret = osEE_rpc_request(target_core, service, param1, param2);

    return (ret == E_OS_SYS_RPC_REQUEST_PENDING) ? E_OK : ret;
}

void osEE_rpc_handler_ccb(OsEE_CCB *p_ccb)
{
    OsEE_CDB *p_cdb;
    OsEE_RpcQueue_t *p_queue;
    CoreIdType slot;
    uint8_t index;

    if (p_ccb == NULL) {
        p_ccb = osEE_get_ccb(osEE_get_curr_core_id());
    }
    if (p_ccb == NULL) {
        return;
    }
    slot = p_ccb->core_id;
    if (slot >= (CoreIdType)OS_CORE_MAX_NUM) {
        slot = osEE_get_curr_core_id();
    }
    if (slot >= (CoreIdType)OS_CORE_MAX_NUM) {
        slot = (CoreIdType)(OS_CORE_MAX_NUM - 1U);
    }
    if (osEE_rpc_handler_busy[slot] != FALSE) {
        return;
    }
    osEE_rpc_handler_busy[slot] = TRUE;

    p_cdb = osEE_rpc_cdb_of_ccb(p_ccb);
    p_queue = &p_ccb->rpc_queue;

    osEE_hal_spin_lock(&p_queue->lock);
    while (p_queue->count > 0U) {
        index = p_queue->head;
        p_queue->buf[index].result =
            osEE_rpc_execute(p_ccb, p_cdb, &p_queue->buf[index]);
        p_queue->buf[index].completed = TRUE;
        p_queue->buf[index].used = 0U;
        p_queue->head =
            (uint8_t)((index + 1U) % (uint8_t)OS_RPC_QUEUE_DEPTH);
        --p_queue->count;
    }
    osEE_hal_spin_unlock(&p_queue->lock);

    osEE_rpc_handler_busy[slot] = FALSE;
}

void osEE_rpc_handler_current(void)
{
    osEE_rpc_handler_ccb(osEE_get_ccb(osEE_get_curr_core_id()));
}

void osEE_rpc_handler(OsEE_CCB *p_ccb)
{
    osEE_rpc_handler_ccb(p_ccb);
}

uint16_t osEE_rpc_get_pending(CoreIdType core_id)
{
    OsEE_CCB *p_ccb = osEE_rpc_ccb_of_core(core_id);

    if (p_ccb == NULL) {
        return 0U;
    }
    return (uint16_t)p_ccb->rpc_queue.count;
}

const OsEE_RpcRequestType *osEE_rpc_get_last_completed(CoreIdType core_id)
{
    OsEE_CCB *p_ccb = osEE_rpc_ccb_of_core(core_id);
    uint8_t index;

    if (p_ccb == NULL) {
        return NULL;
    }
    index = (uint8_t)((p_ccb->rpc_queue.tail +
                       (uint8_t)OS_RPC_QUEUE_DEPTH - 1U) %
                      (uint8_t)OS_RPC_QUEUE_DEPTH);
    if (p_ccb->rpc_queue.buf[index].completed == FALSE) {
        return NULL;
    }
    return &p_ccb->rpc_queue.buf[index];
}

void osEE_action_queue_init(OsEE_CCB *p_ccb)
{
    uint8_t i;

    if (p_ccb == NULL) {
        return;
    }
    p_ccb->action_async_queue.head = 0U;
    p_ccb->action_async_queue.tail = 0U;
    p_ccb->action_async_queue.count = 0U;
    osEE_hal_spin_init_lock(&p_ccb->action_async_queue.lock);
    for (i = 0U; i < (uint8_t)OS_ACTION_QUEUE_DEPTH; ++i) {
        p_ccb->action_async_queue.buf[i].type = ACTION_ACTIVATE_TASK;
        p_ccb->action_async_queue.buf[i].param1 = 0U;
        p_ccb->action_async_queue.buf[i].param2 = 0U;
    }
}

StatusType osEE_action_queue_enqueue(CoreIdType target_core,
                                     OsEE_ActionType type,
                                     uint32_t param1, uint32_t param2)
{
    OsEE_CCB *p_ccb = osEE_rpc_ccb_of_core(target_core);
    OsEE_ActionQueue_t *p_queue;
    OsEE_ActionEntryType *p_entry;
    CoreNumType const core_num = osEE_rpc_core_num();

    if ((target_core >= (CoreIdType)core_num) ||
        (target_core >= (CoreIdType)OS_CORE_MAX_NUM) || (p_ccb == NULL)) {
        return E_OS_ID;
    }
    if ((OsEE_reg)type > (OsEE_reg)ACTION_TERMINATE_TASK) {
        return E_OS_VALUE;
    }
    p_queue = &p_ccb->action_async_queue;
    osEE_hal_spin_lock(&p_queue->lock);
    if (p_queue->count >= (uint8_t)OS_ACTION_QUEUE_DEPTH) {
        osEE_hal_spin_unlock(&p_queue->lock);
        return E_OS_CORE;
    }
    p_entry = &p_queue->buf[p_queue->tail];
    p_entry->type = type;
    p_entry->param1 = param1;
    p_entry->param2 = param2;
    p_queue->tail =
        (uint8_t)((p_queue->tail + 1U) % (uint8_t)OS_ACTION_QUEUE_DEPTH);
    ++p_queue->count;
    osEE_hal_spin_unlock(&p_queue->lock);
    osEE_hal_signal_core(target_core);
    return E_OK;
}

void osEE_action_queue_consume(OsEE_CCB *p_ccb)
{
    OsEE_ActionQueue_t *p_queue;
    OsEE_ActionEntryType entries[OS_ACTION_QUEUE_DEPTH];
    OsEE_CDB *p_cdb;
    uint8_t count;
    uint8_t i;

    if (p_ccb == NULL) {
        p_ccb = osEE_get_ccb(osEE_get_curr_core_id());
    }
    if (p_ccb == NULL) {
        return;
    }
    p_queue = &p_ccb->action_async_queue;
    p_cdb = osEE_rpc_cdb_of_ccb(p_ccb);
    count = 0U;

    osEE_hal_spin_lock(&p_queue->lock);
    while ((p_queue->count > 0U) &&
           (count < (uint8_t)OS_ACTION_QUEUE_DEPTH)) {
        entries[count] = p_queue->buf[p_queue->head];
        p_queue->head =
            (uint8_t)((p_queue->head + 1U) % (uint8_t)OS_ACTION_QUEUE_DEPTH);
        --p_queue->count;
        ++count;
    }
    osEE_hal_spin_unlock(&p_queue->lock);

    for (i = 0U; i < count; ++i) {
        switch (entries[i].type) {
        case ACTION_ACTIVATE_TASK:
            (void)osEE_rpc_activate_task(p_ccb, p_cdb,
                                         (TaskType)entries[i].param1);
            break;
        case ACTION_SET_EVENT:
            (void)osEE_rpc_set_event(p_ccb, p_cdb,
                                     (TaskType)entries[i].param1,
                                     (EventMaskType)entries[i].param2);
            break;
        case ACTION_TERMINATE_TASK:
            (void)osEE_rpc_terminate_task(p_ccb, p_cdb,
                                          (TaskType)entries[i].param1);
            break;
        default:
            break;
        }
    }
}

static StatusType osEE_async_target(TaskType TaskId, CoreIdType *p_core)
{
    OsEE_TDB *p_tdb = osEE_rpc_tdb(TaskId);

    if ((p_tdb == NULL) || (p_tdb->task_type > OSEE_TASK_TYPE_EXTENDED)) {
        return E_OS_ID;
    }
    *p_core = p_tdb->orig_core_id;
    return E_OK;
}

StatusType ActivateTaskAsyn(TaskType TaskId)
{
    CoreIdType target;
    StatusType ret = osEE_async_target(TaskId, &target);

    if (ret != E_OK) {
        return ret;
    }
    return osEE_action_queue_enqueue(target, ACTION_ACTIVATE_TASK,
                                     (uint32_t)TaskId, 0U);
}

#if (defined(OSEE_HAS_EVENTS))
StatusType SetEventAsyn(TaskType TaskId, EventMaskType Mask)
{
    CoreIdType target;
    StatusType ret = osEE_async_target(TaskId, &target);

    if (ret != E_OK) {
        return ret;
    }
    return osEE_action_queue_enqueue(target, ACTION_SET_EVENT,
                                     (uint32_t)TaskId, (uint32_t)Mask);
}

StatusType ClearEventAsyn(TaskType TaskId, EventMaskType Mask)
{
    CoreIdType target;
    StatusType ret = osEE_async_target(TaskId, &target);

    if (ret != E_OK) {
        return ret;
    }
    return osEE_rpc_request_async(target, RPC_SVC_CLEAR_EVENT,
                                  (uint32_t)TaskId, (uint32_t)Mask);
}
#endif /* OSEE_HAS_EVENTS */

StatusType TerminateTaskAsyn(TaskType TaskId)
{
    CoreIdType target;
    StatusType ret = osEE_async_target(TaskId, &target);

    if (ret != E_OK) {
        return ret;
    }
    return osEE_action_queue_enqueue(target, ACTION_TERMINATE_TASK,
                                     (uint32_t)TaskId, 0U);
}

#endif /* !OSEE_SINGLECORE */
