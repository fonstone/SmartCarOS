/**
 * @file    ee_os_event_api.h
 * @brief   Public API wrapper layer for Event control services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_EVENT_API_H
#define OSEE_OS_EVENT_API_H

#include "ee_os_event_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if (defined(OSEE_HAS_EVENTS))

FUNC(StatusType, OS_CODE) OSEE_WRAP(EventSetEvent)
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(EventMaskType, AUTOMATIC) Mask
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(EventClearEvent)
(
  VAR(EventMaskType, AUTOMATIC) Mask
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(EventGetEvent)
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(EventMaskRefType, AUTOMATIC) Event
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(EventWaitEvent)
(
  VAR(EventMaskType, AUTOMATIC) Mask
);

#endif /* defined(OSEE_HAS_EVENTS) */

#endif /* OSEE_OS_EVENT_API_H */
