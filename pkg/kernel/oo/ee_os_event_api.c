/**
 * @file    ee_os_event_api.c
 * @brief   Public API wrapper layer for Event control services.
 */

#include "ee_os_event_api.h"
#include "ee_os_event_kernel.h"

#if (defined(OSEE_HAS_EVENTS))

FUNC(StatusType, OS_CODE) OSEE_WRAP(EventSetEvent)
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(EventMaskType, AUTOMATIC) Mask
)
{
  return osEE_oo_EventSetEvent(TaskID, Mask);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(EventClearEvent)
(
  VAR(EventMaskType, AUTOMATIC) Mask
)
{
  return osEE_oo_EventClearEvent(Mask);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(EventGetEvent)
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(EventMaskRefType, AUTOMATIC) Event
)
{
  return osEE_oo_EventGetEvent(TaskID, Event);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(EventWaitEvent)
(
  VAR(EventMaskType, AUTOMATIC) Mask
)
{
  return osEE_oo_EventWaitEvent(Mask);
}

#endif /* defined(OSEE_HAS_EVENTS) */
