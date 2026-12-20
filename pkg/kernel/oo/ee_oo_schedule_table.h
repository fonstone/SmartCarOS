/**
 * @file    ee_oo_schedule_table.h
 * @brief   SmartCarOs 调度表（Schedule Table）状态机与同步。
 *
 * 调度表由系统 Counter 驱动：每个 tick 比较已过时间与到期点偏移，
 * 依次执行动作并推进索引；支持 Next/Sync/Async 与重复表。
 * 以 OSEE_HAS_SCHEDULE_TABLES 门控。
 */

#ifndef OSEE_OO_SCHEDULE_TABLE_H
#define OSEE_OO_SCHEDULE_TABLE_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_SCHEDULE_TABLES))

#ifndef OS_APPL_CODE
#define OS_APPL_CODE
#endif

#ifndef OSEE_SCHEDULE_TABLE_TYPE
#define OSEE_SCHEDULE_TABLE_TYPE   VAR(OsEE_reg, TYPEDEF)
#endif
typedef OSEE_SCHEDULE_TABLE_TYPE ScheduleTableType;
#define INVALID_SCHEDULE_TABLE      ((ScheduleTableType)-1)

/** @brief 调度表状态。 */
typedef uint8_t ScheduleTableStatusType;
#define SCHEDULETABLE_STOPPED                   ((ScheduleTableStatusType)0U)
#define SCHEDULETABLE_NEXT                      ((ScheduleTableStatusType)1U)
#define SCHEDULETABLE_WAITING                   ((ScheduleTableStatusType)2U)
#define SCHEDULETABLE_RUNNING                   ((ScheduleTableStatusType)3U)
#define SCHEDULETABLE_RUNNING_AND_SYNCHRONOUS   ((ScheduleTableStatusType)7U)

/** @brief 到期点动作。 */
typedef P2FUNC(void, OS_APPL_CODE, OsEE_StActionType)(void);

/** @brief 到期点。 */
typedef struct OsEE_StExpiryPointType_tag {
    TickType             offset;
    OsEE_StActionType    action;
} OSEE_CONST OsEE_StExpiryPointType;

/** @brief 调度表常量描述。 */
typedef struct OsEE_SchedTabDBType_tag {
    P2CONST(OsEE_StExpiryPointType, OS_APPL_CONST, AUTOMATIC) points;
    uint16_t               pointCount;
    TickType             duration;
    OsEE_bool            repeating;
} OSEE_CONST OsEE_SchedTabDBType;

/** @brief 调度表运行期控制块。 */
typedef struct OsEE_SchedTabCBType_tag {
    ScheduleTableStatusType status;
    TickType                startValue;
    uint16_t                  pointIndex;
    ScheduleTableType       nextTable;
    OsEE_bool               async;
} OsEE_SchedTabCBType;

/** @brief 初始化全部调度表。 */
void osEE_schedule_table_init(void);

/** @brief 停止全部调度表（关机清理）。 */
void osEE_schedule_table_stop_all(void);

/** @brief 以相对偏移启动调度表。 */
StatusType osEE_start_schedule_table_rel(ScheduleTableType tableId, TickType offset);

/** @brief 以绝对 Counter 值启动调度表。 */
StatusType osEE_start_schedule_table_abs(ScheduleTableType tableId, TickType start);

/** @brief 停止调度表。 */
StatusType osEE_stop_schedule_table(ScheduleTableType tableId);

/** @brief 读取状态。 */
StatusType osEE_get_schedule_table_status(ScheduleTableType tableId,
                                          ScheduleTableStatusType *status);

/** @brief 将调度表同步到给定 Counter 值。 */
StatusType osEE_sync_schedule_table(ScheduleTableType tableId, TickType value);

/** @brief 转为异步运行。 */
StatusType osEE_set_schedule_table_async(ScheduleTableType tableId);

/** @brief 指定下一张表。 */
StatusType osEE_next_schedule_table(ScheduleTableType tableId,
                                    ScheduleTableType nextTable);

/** @brief Counter tick 入口，由 osEE_counter_increment 调用。 */
void osEE_schedule_table_tick(TickType counterValue);

/* AUTOSAR 公开 API（薄封装）。 */
typedef P2VAR(ScheduleTableStatusType, TYPEDEF, OS_APPL_DATA)
  ScheduleTableStatusRefType;

FUNC(StatusType, OS_CODE) StartScheduleTableRel(ScheduleTableType ScheduleTableID,
                                                TickType Offset);
FUNC(StatusType, OS_CODE) StartScheduleTableAbs(ScheduleTableType ScheduleTableID,
                                                TickType Start);
FUNC(StatusType, OS_CODE) StopScheduleTable(ScheduleTableType ScheduleTableID);
FUNC(StatusType, OS_CODE) GetScheduleTableStatus(
  ScheduleTableType ScheduleTableID,
  ScheduleTableStatusRefType ScheduleStatus);
FUNC(StatusType, OS_CODE) SyncScheduleTable(ScheduleTableType ScheduleTableID,
                                            TickType Value);
FUNC(StatusType, OS_CODE) SetScheduleTableAsync(ScheduleTableType ScheduleTableID);
FUNC(StatusType, OS_CODE) NextScheduleTable(ScheduleTableType ScheduleTableID_From,
                                            ScheduleTableType ScheduleTableID_To);

#endif /* OSEE_HAS_SCHEDULE_TABLES */

#endif /* OSEE_OO_SCHEDULE_TABLE_H */
