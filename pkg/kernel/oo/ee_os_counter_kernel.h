/**
 * @file    ee_os_counter_kernel.h
 * @brief   Kernel behaviour layer prototypes for Counter services.
 */

#ifndef OSEE_OS_COUNTER_KERNEL_H
#define OSEE_OS_COUNTER_KERNEL_H

#include "ee_os_counter_types_kernel.h"

#if (defined(OSEE_HAS_COUNTERS))

FUNC(StatusType, OS_CODE) osEE_oo_CounterIncrementCounter
(
  VAR(CounterType, AUTOMATIC) CounterID
);

FUNC(StatusType, OS_CODE) osEE_oo_CounterGetCounterValue
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value
);

FUNC(StatusType, OS_CODE) osEE_oo_CounterGetElapsedValue
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value,
  VAR(TickRefType, AUTOMATIC) ElapsedValue
);

#endif /* defined(OSEE_HAS_COUNTERS) */

#endif /* OSEE_OS_COUNTER_KERNEL_H */
