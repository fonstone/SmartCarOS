/**
 * @file    ee_os_counter_api.c
 * @brief   Public API wrapper layer for Counter services.
 */

#include "ee_os_counter_api.h"
#include "ee_os_counter_kernel.h"

#if (defined(OSEE_HAS_COUNTERS))

FUNC(StatusType, OS_CODE) OSEE_WRAP(CounterIncrementCounter)
(
  VAR(CounterType, AUTOMATIC) CounterID
)
{
  return osEE_oo_CounterIncrementCounter(CounterID);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(CounterGetCounterValue)
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value
)
{
  return osEE_oo_CounterGetCounterValue(CounterID, Value);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(CounterGetElapsedValue)
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value,
  VAR(TickRefType, AUTOMATIC) ElapsedValue
)
{
  return osEE_oo_CounterGetElapsedValue(CounterID, Value, ElapsedValue);
}

#endif /* defined(OSEE_HAS_COUNTERS) */
