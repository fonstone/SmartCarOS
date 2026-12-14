/**
 * @file    ee_oo_trace.h
 * @brief   SmartCarOs ARTI/ORTI 事件跟踪。
 */

#ifndef OSEE_OO_TRACE_H
#define OSEE_OO_TRACE_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_ARTI))

#ifndef OSEE_TRACE_RING_SIZE
#define OSEE_TRACE_RING_SIZE    64U
#endif

/** @brief 事件类型。 */
typedef uint8_t OsEE_TraceEventType;
#define OSEE_TRACE_TASK_START   ((OsEE_TraceEventType)0U)
#define OSEE_TRACE_TASK_STOP    ((OsEE_TraceEventType)1U)
#define OSEE_TRACE_ISR_ENTER    ((OsEE_TraceEventType)2U)
#define OSEE_TRACE_ISR_EXIT     ((OsEE_TraceEventType)3U)
#define OSEE_TRACE_SCHEDULE     ((OsEE_TraceEventType)4U)
#define OSEE_TRACE_ALARM        ((OsEE_TraceEventType)5U)
#define OSEE_TRACE_PROTECTION   ((OsEE_TraceEventType)6U)
#define OSEE_TRACE_RPC          ((OsEE_TraceEventType)7U)

/** @brief 跟踪记录。 */
typedef struct OsEE_TraceEventRecordType_tag {
    uint32_t           timestamp;
    OsEE_TraceEventType type;
    uint16_t           id;
    uint32_t           param;
} OsEE_TraceEventRecordType;

/** @brief 初始化/清空。 */
void osEE_trace_init(void);
void osEE_trace_reset(void);

/** @brief 记录事件。 */
void osEE_trace_record(OsEE_TraceEventType type, uint16_t id, uint32_t param);

/** @brief 读取事件数量。 */
uint16_t osEE_trace_count(void);

/** @brief 按索引读取（0 为最旧）。 */
OsEE_bool osEE_trace_read(uint16_t index, OsEE_TraceEventRecordType *event);

#endif /* OSEE_HAS_ARTI */

#endif /* OSEE_OO_TRACE_H */
