/**
 * @file    ee_os_counter_api.h
 * @brief   Public API wrapper layer for Counter services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_COUNTER_API_H
#define OSEE_OS_COUNTER_API_H

#include "ee_os_counter_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if (defined(OSEE_HAS_COUNTERS))

FUNC(StatusType, OS_CODE) OSEE_WRAP(CounterIncrementCounter)
(
  VAR(CounterType, AUTOMATIC) CounterID
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(CounterGetCounterValue)
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(CounterGetElapsedValue)
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value,
  VAR(TickRefType, AUTOMATIC) ElapsedValue
);

#endif /* defined(OSEE_HAS_COUNTERS) */

#endif /* OSEE_OS_COUNTER_API_H */
