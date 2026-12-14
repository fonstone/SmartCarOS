/**
 * @file    ee_os_task_api.c
 * @brief   Public API wrapper layer for Task management services.
 */

#include "ee_os_task_api.h"
#include "ee_os_task_kernel.h"

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskActivate)
(
  VAR(TaskType, AUTOMATIC) TaskID
)
{
  return osEE_oo_TaskActivate(TaskID);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskChain)
(
  VAR(TaskType, AUTOMATIC) TaskID
)
{
  return osEE_oo_TaskChain(TaskID);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskTerminate)
(
  void
)
{
  return osEE_oo_TaskTerminate();
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskGetID)
(
  VAR(TaskRefType, AUTOMATIC) TaskID
)
{
  return osEE_oo_TaskGetID(TaskID);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskGetState)
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(TaskStateRefType, AUTOMATIC) State
)
{
  return osEE_oo_TaskGetState(TaskID, State);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskSchedule)
(
  void
)
{
  return osEE_oo_TaskSchedule();
}
