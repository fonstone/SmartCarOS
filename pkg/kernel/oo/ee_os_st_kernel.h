/**
 * @file    ee_os_st_kernel.h
 * @brief   Kernel behaviour layer prototypes for Schedule Table services.
 */

#ifndef OSEE_OS_ST_KERNEL_H
#define OSEE_OS_ST_KERNEL_H

#include "ee_os_st_types_kernel.h"

#if (defined(OSEE_HAS_SCHEDULE_TABLES))

FUNC(StatusType, OS_CODE) osEE_oo_StStartScheduleTableRel
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Offset
);

FUNC(StatusType, OS_CODE) osEE_oo_StStartScheduleTableAbs
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Start
);

FUNC(StatusType, OS_CODE) osEE_oo_StStopScheduleTable
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
);

FUNC(StatusType, OS_CODE) osEE_oo_StGetScheduleTableStatus
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(ScheduleTableStatusRefType, AUTOMATIC) ScheduleStatus
);

FUNC(StatusType, OS_CODE) osEE_oo_StSyncScheduleTable
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID,
  VAR(TickType, AUTOMATIC) Value
);

FUNC(StatusType, OS_CODE) osEE_oo_StSetScheduleTableAsync
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID
);

FUNC(StatusType, OS_CODE) osEE_oo_StNextScheduleTable
(
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_From,
  VAR(ScheduleTableType, AUTOMATIC) ScheduleTableID_To
);

#endif /* defined(OSEE_HAS_SCHEDULE_TABLES) */

#endif /* OSEE_OS_ST_KERNEL_H */
