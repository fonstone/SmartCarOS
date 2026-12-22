/**
 * @file    ee_oo_trace.c
 * @brief   ARTI event ring buffer and ORTI compatibility queries.
 */

#include "ee_oo_trace.h"

#if (defined(OSEE_HAS_ARTI))

#include "ee_kernel.h"

static Arti_EventEntryType arti_event_buf[ARTI_MAX_EVENT_NUM];
static uint16_t arti_write_idx;
static uint16_t arti_read_idx;
static uint16_t arti_event_count;
static boolean arti_overflow_flag;

#if defined(__GNUC__)
#define OSEE_TRACE_WEAK     __attribute__((weak))
#else
#define OSEE_TRACE_WEAK
#endif

OSEE_TRACE_WEAK uint32_t osEE_trace_hal_get_tick(void)
{
    static uint32_t tick;
    ++tick;
    return tick;
}

static uint8_t osEE_trace_legacy_to_arti(OsEE_TraceEventType type)
{
    switch (type) {
    case OSEE_TRACE_TASK_START:
        return ARTI_EVENT_TASK_ACTIVATE;
    case OSEE_TRACE_TASK_STOP:
        return ARTI_EVENT_TASK_TERMINATE;
    case OSEE_TRACE_ISR_ENTER:
        return ARTI_EVENT_ISR_ENTER;
    case OSEE_TRACE_ISR_EXIT:
        return ARTI_EVENT_ISR_EXIT;
    case OSEE_TRACE_SCHEDULE:
        return ARTI_EVENT_TASK_PREEMPT;
    case OSEE_TRACE_ALARM:
        return ARTI_EVENT_TASK_READY;
    case OSEE_TRACE_PROTECTION:
        return ARTI_EVENT_PROTECTION_ERROR;
    case OSEE_TRACE_RPC:
    default:
        return ARTI_EVENT_SYSTEM_ERROR;
    }
}

static OsEE_TraceEventType osEE_trace_arti_to_legacy(uint8_t event_id)
{
    switch (event_id) {
    case ARTI_EVENT_TASK_ACTIVATE:
        return OSEE_TRACE_TASK_START;
    case ARTI_EVENT_TASK_TERMINATE:
        return OSEE_TRACE_TASK_STOP;
    case ARTI_EVENT_TASK_PREEMPT:
        return OSEE_TRACE_SCHEDULE;
    case ARTI_EVENT_ISR_ENTER:
        return OSEE_TRACE_ISR_ENTER;
    case ARTI_EVENT_ISR_EXIT:
        return OSEE_TRACE_ISR_EXIT;
    case ARTI_EVENT_PROTECTION_ERROR:
        return OSEE_TRACE_PROTECTION;
    case ARTI_EVENT_TASK_READY:
    case ARTI_EVENT_TASK_WAIT:
        return OSEE_TRACE_ALARM;
    case ARTI_EVENT_SYSTEM_ERROR:
    default:
        return OSEE_TRACE_RPC;
    }
}

void osEE_trace_init(void)
{
    arti_write_idx = 0U;
    arti_read_idx = 0U;
    arti_event_count = 0U;
    arti_overflow_flag = FALSE;
}

void osEE_trace_reset(void)
{
    osEE_trace_init();
}

void osEE_arti_record_event(uint8_t eventId, uint16_t ctxId,
                            uint16_t param1, uint16_t param2)
{
    OsEE_reg flags;
    Arti_EventEntryType *p_entry;

    flags = osEE_hal_begin_nested_primitive();

    p_entry = &arti_event_buf[arti_write_idx];
    p_entry->timestamp = osEE_trace_hal_get_tick();
    p_entry->eventId = eventId;
    p_entry->ctxId = ctxId;
    p_entry->param1 = param1;
    p_entry->param2 = param2;

    arti_write_idx = (uint16_t)((arti_write_idx + 1U) % ARTI_MAX_EVENT_NUM);
    if (arti_event_count >= ARTI_MAX_EVENT_NUM) {
        arti_overflow_flag = TRUE;
        arti_read_idx = (uint16_t)((arti_read_idx + 1U) % ARTI_MAX_EVENT_NUM);
    } else {
        ++arti_event_count;
    }

    osEE_hal_end_nested_primitive(flags);
}

boolean osEE_arti_read_event(Arti_EventEntryType *p_event)
{
    OsEE_reg flags;
    boolean ret = FALSE;

    if (p_event == NULL) {
        return FALSE;
    }

    flags = osEE_hal_begin_nested_primitive();
    if (arti_event_count > 0U) {
        *p_event = arti_event_buf[arti_read_idx];
        arti_read_idx = (uint16_t)((arti_read_idx + 1U) % ARTI_MAX_EVENT_NUM);
        --arti_event_count;
        ret = TRUE;
    }
    osEE_hal_end_nested_primitive(flags);
    return ret;
}

boolean osEE_arti_is_overflow(void)
{
    return arti_overflow_flag;
}

uint16_t osEE_arti_get_event_count(void)
{
    return arti_event_count;
}

void osEE_trace_record(OsEE_TraceEventType type, uint16_t id, uint32_t param)
{
    osEE_arti_record_event(osEE_trace_legacy_to_arti(type), id,
                           (uint16_t)(param & 0xFFFFUL),
                           (uint16_t)((param >> 16U) & 0xFFFFUL));
}

uint16_t osEE_trace_count(void)
{
    return arti_event_count;
}

OsEE_bool osEE_trace_read(uint16_t index, OsEE_TraceEventRecordType *event)
{
    uint16_t slot;
    const Arti_EventEntryType *p_entry;

    if ((event == NULL) || (index >= arti_event_count)) {
        return OSEE_FALSE;
    }
    slot = (uint16_t)((arti_read_idx + index) % ARTI_MAX_EVENT_NUM);
    p_entry = &arti_event_buf[slot];
    event->timestamp = p_entry->timestamp;
    event->type = osEE_trace_arti_to_legacy(p_entry->eventId);
    event->id = p_entry->ctxId;
    event->param = ((uint32_t)p_entry->param2 << 16U) |
                   (uint32_t)p_entry->param1;
    return OSEE_TRUE;
}

StatusType ORTI_GetTaskStatus(TaskType TaskID, TaskStateRefType State)
{
    OsEE_KDB *p_kdb;
    OsEE_TDB *p_tdb;

    if (State == NULL) {
        return E_OS_PARAM_POINTER;
    }
    p_kdb = osEE_get_kernel();
    if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL) ||
        (TaskID >= (TaskType)p_kdb->tdb_array_size)) {
        return E_OS_ID;
    }
    p_tdb = (*p_kdb->p_tdb_ptr_array)[TaskID];
    if ((p_tdb == NULL) || (p_tdb->p_tcb == NULL)) {
        return E_OS_ID;
    }
    *State = p_tdb->p_tcb->status;
    return E_OK;
}

StatusType ORTI_GetResourceStatus(ResourceType ResourceID,
                                  OsEE_bool *pLocked)
{
    OsEE_KDB *p_kdb;
    OsEE_MDB *p_mdb;

    if (pLocked == NULL) {
        return E_OS_PARAM_POINTER;
    }
    p_kdb = osEE_get_kernel();
#if (defined(OSEE_HAS_RESOURCES))
    if ((p_kdb == NULL) || (p_kdb->p_res_ptr_array == NULL) ||
        (ResourceID >= (ResourceType)p_kdb->res_array_size)) {
        return E_OS_ID;
    }
    p_mdb = (*p_kdb->p_res_ptr_array)[ResourceID];
    if ((p_mdb == NULL) || (p_mdb->p_mcb == NULL)) {
        return E_OS_ID;
    }
#if (defined(OSEE_HAS_CHECKS))
    *pLocked = p_mdb->p_mcb->locked;
#else
    *pLocked = OSEE_FALSE;
#endif
#else
    (void)p_kdb;
    (void)ResourceID;
    *pLocked = OSEE_FALSE;
#endif
    return E_OK;
}

StatusType ORTI_GetCurrentTask(TaskRefType pTask)
{
    OsEE_CDB *p_cdb;
    OsEE_TDB *p_tdb;

    if (pTask == NULL) {
        return E_OS_PARAM_POINTER;
    }
    p_cdb = osEE_get_curr_core();
    if ((p_cdb == NULL) || (p_cdb->p_ccb == NULL)) {
        return E_OS_ID;
    }
    p_tdb = p_cdb->p_ccb->p_curr;
    if (p_tdb == NULL) {
        return E_OS_ID;
    }
    *pTask = p_tdb->tid;
    return E_OK;
}

#endif /* OSEE_HAS_ARTI */
