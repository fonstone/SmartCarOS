/**
 * @file    ee_os_st_api.c
 * @brief   Public API wrapper layer for Schedule Table services.
 */

#include "ee_os_st_api.h"
#include "ee_os_st_kernel.h"

#if (defined(OSEE_HAS_SCHEDULE_TABLES))

FUNC(StatusType, OS_CODE) OSEE_WRAP(StStartScheduleTableRel)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Offset
)
{
  return osEE_oo_StStartScheduleTableRel(ScheduleTableID, Offset);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(StStartScheduleTableAbs)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Start
)
{
  return osEE_oo_StStartScheduleTableAbs(ScheduleTableID, Start);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(StStopScheduleTable)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
)
{
  return osEE_oo_StStopScheduleTable(ScheduleTableID);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(StGetScheduleTableStatus)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(ScheduleTableStatusRefType, AUTOMATIC) ScheduleStatus
)
{
  return osEE_oo_StGetScheduleTableStatus(ScheduleTableID, ScheduleStatus);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(StSyncScheduleTable)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Value
)
{
  return osEE_oo_StSyncScheduleTable(ScheduleTableID, Value);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(StSetScheduleTableAsync)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
)
{
  return osEE_oo_StSetScheduleTableAsync(ScheduleTableID);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(StNextScheduleTable)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_From,
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_To
)
{
  return osEE_oo_StNextScheduleTable(ScheduleTableID_From, ScheduleTableID_To);
}

#endif /* defined(OSEE_HAS_SCHEDULE_TABLES) */
