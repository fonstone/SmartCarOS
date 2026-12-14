/**
 * @file    ee_os_counter_kernel.c
 * @brief   Kernel behaviour layer for Counter services.
 */

#include "ee_os_counter_kernel.h"
#include "ee_os_counter_api.h"
#include "ee_oo_api_osek.h"


#if (defined(OSEE_HAS_COUNTERS))

FUNC(StatusType, OS_CODE) osEE_oo_CounterIncrementCounter
(
  VAR(CounterType, AUTOMATIC) CounterID
)
{
  return IncrementCounter(CounterID);
}

FUNC(StatusType, OS_CODE) osEE_oo_CounterGetCounterValue
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value
)
{
  return GetCounterValue(CounterID, Value);
}

FUNC(StatusType, OS_CODE) osEE_oo_CounterGetElapsedValue
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value,
  VAR(TickRefType, AUTOMATIC) ElapsedValue
)
{
  return GetElapsedValue(CounterID, Value, ElapsedValue);
}

#endif /* defined(OSEE_HAS_COUNTERS) */
