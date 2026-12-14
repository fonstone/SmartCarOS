/**
 * @file    ee_os_task_kernel.h
 * @brief   Kernel behaviour layer prototypes for Task management services.
 */

#ifndef OSEE_OS_TASK_KERNEL_H
#define OSEE_OS_TASK_KERNEL_H

#include "ee_os_task_types_kernel.h"

FUNC(StatusType, OS_CODE) osEE_oo_TaskActivate
(
  VAR(TaskType, AUTOMATIC) TaskID
);

FUNC(StatusType, OS_CODE) osEE_oo_TaskChain
(
  VAR(TaskType, AUTOMATIC) TaskID
);

FUNC(StatusType, OS_CODE) osEE_oo_TaskTerminate
(
  void
);

FUNC(StatusType, OS_CODE) osEE_oo_TaskGetID
(
  VAR(TaskRefType, AUTOMATIC) TaskID
);

FUNC(StatusType, OS_CODE) osEE_oo_TaskGetState
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(TaskStateRefType, AUTOMATIC) State
);

FUNC(StatusType, OS_CODE) osEE_oo_TaskSchedule
(
  void
);

#endif /* OSEE_OS_TASK_KERNEL_H */
