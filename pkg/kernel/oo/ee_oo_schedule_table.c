/**
 * @file    ee_oo_schedule_table.c
 * @brief   调度表实现：到期点推进、重复、下一张表、同步/异步。
 */

#include "ee_oo_schedule_table.h"

#if (defined(OSEE_HAS_SCHEDULE_TABLES))

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK)) || \
    (defined(OSEE_HAS_OS_APPLICATIONS)) || \
    (defined(OSEE_HAS_TRUSTED_FUNCTION)) || \
    (defined(OSEE_HAS_PERIPHERAL_PROTECTION))
#include "ee_oo_protection.h"
#define OSEE_ST_HAS_APP_OWNER 1
#endif

#ifndef OSEE_SCHEDULE_TABLE_NUMBER
#define OSEE_SCHEDULE_TABLE_NUMBER  2U
#endif

/* 默认配置：两张 300 tick 的重复表，动作由集成方替换。 */
static void osEE_st_action_default(void)
{
    /* 默认空动作；由配置工具生成具体动作。 */
}

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const OsEE_StExpiryPointType osEE_st_points_0[] = {
    { 0U,   osEE_st_action_default },
    { 100U, osEE_st_action_default },
    { 200U, osEE_st_action_default }
};

static const OsEE_StExpiryPointType osEE_st_points_1[] = {
    { 0U,   osEE_st_action_default },
    { 150U, osEE_st_action_default }
};

static const OsEE_SchedTabDBType osEE_st_db[OSEE_SCHEDULE_TABLE_NUMBER] = {
    { osEE_st_points_0, 3U, 300U, OSEE_TRUE },
    { osEE_st_points_1, 2U, 300U, OSEE_TRUE }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static OsEE_SchedTabCBType osEE_st_cb[OSEE_SCHEDULE_TABLE_NUMBER];
static TickType osEE_st_last_counter;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/**
 * @brief  计算已过 tick（支持回绕）。
 */
static TickType osEE_st_elapsed(TickType start, TickType now)
{
    return (now >= start) ? (TickType)(now - start)
                          : (TickType)(0xFFFFFFFFUL - start + now + 1UL);
}

/**
 * @brief  启动一张表（内部）。
 */
static void osEE_st_start(ScheduleTableType tableId, TickType startValue,
                          uint16_t firstPoint)
{
    osEE_st_cb[tableId].status = SCHEDULETABLE_RUNNING;
    osEE_st_cb[tableId].startValue = startValue;
    osEE_st_cb[tableId].pointIndex = firstPoint;
    osEE_st_cb[tableId].nextTable = INVALID_SCHEDULE_TABLE;
    osEE_st_cb[tableId].async = OSEE_FALSE;
#if (defined(OSEE_ST_HAS_APP_OWNER))
    osEE_acl_register_schedule_owner(osEE_get_current_application_id(),
                                     tableId);
#endif
}

void osEE_schedule_table_init(void)
{
    ScheduleTableType i;

    for (i = 0U; i < (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER; ++i) {
        osEE_st_cb[i].status = SCHEDULETABLE_STOPPED;
        osEE_st_cb[i].startValue = 0U;
        osEE_st_cb[i].pointIndex = 0U;
        osEE_st_cb[i].nextTable = INVALID_SCHEDULE_TABLE;
        osEE_st_cb[i].async = OSEE_FALSE;
    }
    osEE_st_last_counter = 0U;
}

void osEE_schedule_table_stop_all(void)
{
    ScheduleTableType i;

    for (i = 0U; i < (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER; ++i) {
        osEE_st_cb[i].status = SCHEDULETABLE_STOPPED;
        osEE_st_cb[i].nextTable = INVALID_SCHEDULE_TABLE;
        osEE_st_cb[i].async = OSEE_FALSE;
    }
}

StatusType osEE_start_schedule_table_rel(ScheduleTableType tableId, TickType offset)
{
    if (tableId >= (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER) {
        return E_OS_ID;
    }
    if (osEE_st_cb[tableId].status != SCHEDULETABLE_STOPPED) {
        return E_OS_STATE;
    }
    if (offset > osEE_st_db[tableId].duration) {
        return E_OS_VALUE;
    }

    osEE_st_start(tableId, (TickType)(osEE_st_last_counter + offset), 0U);
    return E_OK;
}

StatusType osEE_start_schedule_table_abs(ScheduleTableType tableId, TickType start)
{
    if (tableId >= (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER) {
        return E_OS_ID;
    }
    if (osEE_st_cb[tableId].status != SCHEDULETABLE_STOPPED) {
        return E_OS_STATE;
    }

    osEE_st_start(tableId, start, 0U);
    return E_OK;
}

StatusType osEE_stop_schedule_table(ScheduleTableType tableId)
{
    if (tableId >= (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER) {
        return E_OS_ID;
    }
    if (osEE_st_cb[tableId].status == SCHEDULETABLE_STOPPED) {
        return E_OS_NOFUNC;
    }

    osEE_st_cb[tableId].status = SCHEDULETABLE_STOPPED;
    osEE_st_cb[tableId].nextTable = INVALID_SCHEDULE_TABLE;
    return E_OK;
}

StatusType osEE_get_schedule_table_status(ScheduleTableType tableId,
                                          ScheduleTableStatusType *status)
{
    if ((tableId >= (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER) ||
        (status == NULL)) {
        return E_OS_ID;
    }
    *status = osEE_st_cb[tableId].status;
    return E_OK;
}

StatusType osEE_sync_schedule_table(ScheduleTableType tableId, TickType value)
{
    const OsEE_SchedTabDBType *db;
    OsEE_SchedTabCBType *cb;
    TickType offset;

    if (tableId >= (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER) {
        return E_OS_ID;
    }

    cb = &osEE_st_cb[tableId];
    db = &osEE_st_db[tableId];
    if ((cb->status != SCHEDULETABLE_RUNNING) &&
        (cb->status != SCHEDULETABLE_WAITING) &&
        (cb->status != SCHEDULETABLE_RUNNING_AND_SYNCHRONOUS)) {
        return E_OS_STATE;
    }
    if (cb->pointIndex >= db->pointCount) {
        return E_OS_VALUE;
    }

    offset = db->points[cb->pointIndex].offset;
    cb->startValue = (value >= offset) ? (TickType)(value - offset)
                                       : (TickType)(0xFFFFFFFFUL - offset + value + 1UL);
    cb->status = SCHEDULETABLE_RUNNING_AND_SYNCHRONOUS;
    return E_OK;
}

StatusType osEE_set_schedule_table_async(ScheduleTableType tableId)
{
    if (tableId >= (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER) {
        return E_OS_ID;
    }
    if (osEE_st_cb[tableId].status == SCHEDULETABLE_RUNNING_AND_SYNCHRONOUS) {
        osEE_st_cb[tableId].status = SCHEDULETABLE_RUNNING;
    }
    osEE_st_cb[tableId].async = OSEE_TRUE;
    return E_OK;
}

StatusType osEE_next_schedule_table(ScheduleTableType tableId,
                                    ScheduleTableType nextTable)
{
    if ((tableId >= (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER) ||
        (nextTable >= (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER)) {
        return E_OS_ID;
    }
    if ((osEE_st_cb[tableId].status == SCHEDULETABLE_STOPPED) ||
        (nextTable == tableId)) {
        return E_OS_STATE;
    }

    osEE_st_cb[tableId].nextTable = nextTable;
    osEE_st_cb[tableId].status = SCHEDULETABLE_NEXT;
    return E_OK;
}

void osEE_schedule_table_tick(TickType counterValue)
{
    ScheduleTableType i;

    osEE_st_last_counter = counterValue;

    for (i = 0U; i < (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER; ++i) {
        OsEE_SchedTabCBType *cb = &osEE_st_cb[i];
        const OsEE_SchedTabDBType *db = &osEE_st_db[i];
        TickType elapsed;

        if ((cb->status != SCHEDULETABLE_RUNNING) &&
            (cb->status != SCHEDULETABLE_RUNNING_AND_SYNCHRONOUS) &&
            (cb->status != SCHEDULETABLE_NEXT)) {
            continue;
        }

        elapsed = osEE_st_elapsed(cb->startValue, counterValue);

        while ((cb->pointIndex < db->pointCount) &&
               (elapsed >= db->points[cb->pointIndex].offset)) {
            if (db->points[cb->pointIndex].action != NULL) {
                db->points[cb->pointIndex].action();
            }
            ++cb->pointIndex;
        }

        if (cb->pointIndex < db->pointCount) {
            continue;
        }

        /* 当前表到期：优先启动下一张表。 */
        if (cb->nextTable != INVALID_SCHEDULE_TABLE) {
            ScheduleTableType next = cb->nextTable;
            cb->status = SCHEDULETABLE_STOPPED;
            cb->nextTable = INVALID_SCHEDULE_TABLE;
            osEE_st_start(next, (TickType)(cb->startValue + db->duration), 0U);
        } else if (db->repeating == OSEE_TRUE) {
            cb->startValue = (TickType)(cb->startValue + db->duration);
            cb->pointIndex = 0U;
        } else {
            cb->status = SCHEDULETABLE_STOPPED;
        }
    }
}

FUNC(StatusType, OS_CODE)
  StartScheduleTableRel
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC)          Offset
)
{
  return osEE_start_schedule_table_rel(ScheduleTableID, Offset);
}

FUNC(StatusType, OS_CODE)
  StartScheduleTableAbs
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC)          Start
)
{
  return osEE_start_schedule_table_abs(ScheduleTableID, Start);
}

FUNC(StatusType, OS_CODE)
  StopScheduleTable
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
)
{
  return osEE_stop_schedule_table(ScheduleTableID);
}

FUNC(StatusType, OS_CODE)
  GetScheduleTableStatus
(
  VAR(ScheduleTableType, AUTOMATIC)        ScheduleTableID,
  VAR(ScheduleTableStatusRefType, AUTOMATIC) ScheduleStatus
)
{
  return osEE_get_schedule_table_status(ScheduleTableID, ScheduleStatus);
}

FUNC(StatusType, OS_CODE)
  SyncScheduleTable
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC)          Value
)
{
  return osEE_sync_schedule_table(ScheduleTableID, Value);
}

FUNC(StatusType, OS_CODE)
  SetScheduleTableAsync
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
)
{
  return osEE_set_schedule_table_async(ScheduleTableID);
}

FUNC(StatusType, OS_CODE)
  NextScheduleTable
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_From,
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_To
)
{
  return osEE_next_schedule_table(ScheduleTableID_From, ScheduleTableID_To);
}

#endif /* OSEE_HAS_SCHEDULE_TABLES */
