/**
 * @file    ee_oo_trace.h
 * @brief   SmartCarOs ARTI runtime trace interface and ORTI queries.
 */

#ifndef OSEE_OO_TRACE_H
#define OSEE_OO_TRACE_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_ARTI))

#define ARTI_MAX_EVENT_NUM      256U
#define ARTI_TIMESTAMP_LEN      4U
#define OSEE_TRACE_RING_SIZE    ARTI_MAX_EVENT_NUM

/* Specification event codes. */
#define ARTI_EVENT_TASK_ACTIVATE        ((uint8_t)0x01U)
#define ARTI_EVENT_TASK_TERMINATE       ((uint8_t)0x02U)
#define ARTI_EVENT_TASK_PREEMPT         ((uint8_t)0x03U)
#define ARTI_EVENT_TASK_WAIT            ((uint8_t)0x04U)
#define ARTI_EVENT_TASK_READY           ((uint8_t)0x05U)
#define ARTI_EVENT_ISR_ENTER            ((uint8_t)0x10U)
#define ARTI_EVENT_ISR_EXIT             ((uint8_t)0x11U)
#define ARTI_EVENT_RESOURCE_GET         ((uint8_t)0x20U)
#define ARTI_EVENT_RESOURCE_RELEASE     ((uint8_t)0x21U)
#define ARTI_EVENT_PROTECTION_ERROR     ((uint8_t)0xF0U)
#define ARTI_EVENT_SYSTEM_ERROR         ((uint8_t)0xF1U)

/** @brief ARTI event entry. */
typedef struct Arti_EventEntryType_tag {
    uint32_t timestamp;
    uint8_t  eventId;
    uint16_t ctxId;
    uint16_t param1;
    uint16_t param2;
} Arti_EventEntryType;

/** @brief Legacy trace event type (compatibility wrappers). */
typedef uint8_t OsEE_TraceEventType;
#define OSEE_TRACE_TASK_START   ((OsEE_TraceEventType)0U)
#define OSEE_TRACE_TASK_STOP    ((OsEE_TraceEventType)1U)
#define OSEE_TRACE_ISR_ENTER    ((OsEE_TraceEventType)2U)
#define OSEE_TRACE_ISR_EXIT     ((OsEE_TraceEventType)3U)
#define OSEE_TRACE_SCHEDULE     ((OsEE_TraceEventType)4U)
#define OSEE_TRACE_ALARM        ((OsEE_TraceEventType)5U)
#define OSEE_TRACE_PROTECTION   ((OsEE_TraceEventType)6U)
#define OSEE_TRACE_RPC          ((OsEE_TraceEventType)7U)

/** @brief Legacy trace record layout. */
typedef struct OsEE_TraceEventRecordType_tag {
    uint32_t            timestamp;
    OsEE_TraceEventType type;
    uint16_t            id;
    uint32_t            param;
} OsEE_TraceEventRecordType;

/** @brief Initialize/reset the ARTI ring buffer. */
void osEE_trace_init(void);
void osEE_trace_reset(void);

/** @brief ARTI runtime event recording and reading. */
void osEE_arti_record_event(uint8_t eventId, uint16_t ctxId,
                            uint16_t param1, uint16_t param2);
boolean osEE_arti_read_event(Arti_EventEntryType *p_event);
boolean osEE_arti_is_overflow(void);
uint16_t osEE_arti_get_event_count(void);

/** @brief Legacy trace compatibility API. */
void osEE_trace_record(OsEE_TraceEventType type, uint16_t id, uint32_t param);
uint16_t osEE_trace_count(void);
OsEE_bool osEE_trace_read(uint16_t index, OsEE_TraceEventRecordType *event);

/** @brief OSEK ORTI compatibility queries. */
StatusType ORTI_GetTaskStatus(TaskType TaskID, TaskStateRefType State);
StatusType ORTI_GetResourceStatus(ResourceType ResourceID,
                                  OsEE_bool *pLocked);
StatusType ORTI_GetCurrentTask(TaskRefType pTask);

#endif /* OSEE_HAS_ARTI */

#endif /* OSEE_OO_TRACE_H */
