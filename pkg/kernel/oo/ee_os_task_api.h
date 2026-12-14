/**
 * @file    ee_os_task_api.h
 * @brief   Public API wrapper layer for Task management services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_TASK_API_H
#define OSEE_OS_TASK_API_H

#include "ee_os_task_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskActivate)
(
  VAR(TaskType, AUTOMATIC) TaskID
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskChain)
(
  VAR(TaskType, AUTOMATIC) TaskID
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskTerminate)
(
  void
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskGetID)
(
  VAR(TaskRefType, AUTOMATIC) TaskID
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskGetState)
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(TaskStateRefType, AUTOMATIC) State
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(TaskSchedule)
(
  void
);

#endif /* OSEE_OS_TASK_API_H */
