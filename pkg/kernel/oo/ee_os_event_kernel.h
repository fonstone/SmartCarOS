/**
 * @file    ee_os_event_kernel.h
 * @brief   Kernel behaviour layer prototypes for Event control services.
 */

#ifndef OSEE_OS_EVENT_KERNEL_H
#define OSEE_OS_EVENT_KERNEL_H

#include "ee_os_event_types_kernel.h"

#if (defined(OSEE_HAS_EVENTS))

FUNC(StatusType, OS_CODE) osEE_oo_EventSetEvent
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(EventMaskType, AUTOMATIC) Mask
);

FUNC(StatusType, OS_CODE) osEE_oo_EventClearEvent
(
  VAR(EventMaskType, AUTOMATIC) Mask
);

FUNC(StatusType, OS_CODE) osEE_oo_EventGetEvent
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(EventMaskRefType, AUTOMATIC) Event
);

FUNC(StatusType, OS_CODE) osEE_oo_EventWaitEvent
(
  VAR(EventMaskType, AUTOMATIC) Mask
);

#endif /* defined(OSEE_HAS_EVENTS) */

#endif /* OSEE_OS_EVENT_KERNEL_H */
