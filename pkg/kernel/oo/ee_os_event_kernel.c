/**
 * @file    ee_os_event_kernel.c
 * @brief   Kernel behaviour layer for Event control services.
 */

#include "ee_os_event_kernel.h"
#include "ee_os_event_api.h"
#include "ee_oo_api_osek.h"


#if (defined(OSEE_HAS_EVENTS))

FUNC(StatusType, OS_CODE) osEE_oo_EventSetEvent
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(EventMaskType, AUTOMATIC) Mask
)
{
  return SetEvent(TaskID, Mask);
}

FUNC(StatusType, OS_CODE) osEE_oo_EventClearEvent
(
  VAR(EventMaskType, AUTOMATIC) Mask
)
{
  return ClearEvent(Mask);
}

FUNC(StatusType, OS_CODE) osEE_oo_EventGetEvent
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(EventMaskRefType, AUTOMATIC) Event
)
{
  return GetEvent(TaskID, Event);
}

FUNC(StatusType, OS_CODE) osEE_oo_EventWaitEvent
(
  VAR(EventMaskType, AUTOMATIC) Mask
)
{
  return WaitEvent(Mask);
}

#endif /* defined(OSEE_HAS_EVENTS) */
