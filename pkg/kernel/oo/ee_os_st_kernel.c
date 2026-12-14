/**
 * @file    ee_os_st_kernel.c
 * @brief   Kernel behaviour layer for Schedule Table services.
 */

#include "ee_os_st_kernel.h"
#include "ee_os_st_api.h"
#include "ee_oo_schedule_table.h"


#if (defined(OSEE_HAS_SCHEDULE_TABLES))

FUNC(StatusType, OS_CODE) osEE_oo_StStartScheduleTableRel
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Offset
)
{
  return StartScheduleTableRel(ScheduleTableID, Offset);
}

FUNC(StatusType, OS_CODE) osEE_oo_StStartScheduleTableAbs
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Start
)
{
  return StartScheduleTableAbs(ScheduleTableID, Start);
}

FUNC(StatusType, OS_CODE) osEE_oo_StStopScheduleTable
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
)
{
  return StopScheduleTable(ScheduleTableID);
}

FUNC(StatusType, OS_CODE) osEE_oo_StGetScheduleTableStatus
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(ScheduleTableStatusRefType, AUTOMATIC) ScheduleStatus
)
{
  return GetScheduleTableStatus(ScheduleTableID, ScheduleStatus);
}

FUNC(StatusType, OS_CODE) osEE_oo_StSyncScheduleTable
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Value
)
{
  return SyncScheduleTable(ScheduleTableID, Value);
}

FUNC(StatusType, OS_CODE) osEE_oo_StSetScheduleTableAsync
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
)
{
  return SetScheduleTableAsync(ScheduleTableID);
}

FUNC(StatusType, OS_CODE) osEE_oo_StNextScheduleTable
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_From,
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_To
)
{
  return NextScheduleTable(ScheduleTableID_From, ScheduleTableID_To);
}

#endif /* defined(OSEE_HAS_SCHEDULE_TABLES) */
