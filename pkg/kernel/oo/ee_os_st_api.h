/**
 * @file    ee_os_st_api.h
 * @brief   Public API wrapper layer for Schedule Table services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_ST_API_H
#define OSEE_OS_ST_API_H

#include "ee_os_st_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if (defined(OSEE_HAS_SCHEDULE_TABLES))

FUNC(StatusType, OS_CODE) OSEE_WRAP(StStartScheduleTableRel)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Offset
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(StStartScheduleTableAbs)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Start
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(StStopScheduleTable)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(StGetScheduleTableStatus)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(ScheduleTableStatusRefType, AUTOMATIC) ScheduleStatus
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(StSyncScheduleTable)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Value
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(StSetScheduleTableAsync)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(StNextScheduleTable)
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_From,
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_To
);

#endif /* defined(OSEE_HAS_SCHEDULE_TABLES) */

#endif /* OSEE_OS_ST_API_H */
