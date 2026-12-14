/**
 * @file    ee_os_task_kernel.c
 * @brief   Kernel behaviour layer for Task management services.
 */

#include "ee_os_task_kernel.h"
#include "ee_os_task_api.h"
#include "ee_oo_api_osek.h"


FUNC(StatusType, OS_CODE) osEE_oo_TaskActivate
(
  VAR(TaskType, AUTOMATIC) TaskID
)
{
  return ActivateTask(TaskID);
}

FUNC(StatusType, OS_CODE) osEE_oo_TaskChain
(
  VAR(TaskType, AUTOMATIC) TaskID
)
{
  return ChainTask(TaskID);
}

FUNC(StatusType, OS_CODE) osEE_oo_TaskTerminate
(
  void
)
{
  return TerminateTask();
}

FUNC(StatusType, OS_CODE) osEE_oo_TaskGetID
(
  VAR(TaskRefType, AUTOMATIC) TaskID
)
{
  return GetTaskID(TaskID);
}

FUNC(StatusType, OS_CODE) osEE_oo_TaskGetState
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(TaskStateRefType, AUTOMATIC) State
)
{
  return GetTaskState(TaskID, State);
}

FUNC(StatusType, OS_CODE) osEE_oo_TaskSchedule
(
  void
)
{
  return Schedule();
}
