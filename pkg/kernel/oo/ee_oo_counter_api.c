/**
 * @file    ee_oo_counter_api.c
 * @brief   SmartCarOs Counter 公共服务（AUTOSAR GetCounterValue 等）。
 */

#include "ee_cfg.h"
#include "ee_kernel.h"
#include "ee_oo_api_osek.h"

#if (defined(OSEE_HAS_COUNTERS))

FUNC(StatusType, OS_CODE)
  GetCounterValue
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value
)
{
  P2CONST(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb = osEE_get_kernel();

  if ((Value == NULL) ||
      (CounterID >= (CounterType)p_kdb->counter_array_size)) {
    return E_OS_ID;
  }

  *Value = (*p_kdb->p_counter_ptr_array)[CounterID]->p_counter_cb->value;
  return E_OK;
}

FUNC(StatusType, OS_CODE)
  GetElapsedValue
(
  VAR(CounterType, AUTOMATIC) CounterID,
  VAR(TickRefType, AUTOMATIC) Value,
  VAR(TickRefType, AUTOMATIC) ElapsedValue
)
{
  P2CONST(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb = osEE_get_kernel();
  P2CONST(OsEE_CounterDB, AUTOMATIC, OS_APPL_DATA) p_counter_db;
  TickType current;
  TickType previous;
  TickType max;
  TickType elapsed;

  if ((Value == NULL) || (ElapsedValue == NULL) ||
      (CounterID >= (CounterType)p_kdb->counter_array_size)) {
    return E_OS_ID;
  }

  p_counter_db = (*p_kdb->p_counter_ptr_array)[CounterID];
  previous = *Value;
  max = p_counter_db->info.maxallowedvalue;
  current = p_counter_db->p_counter_cb->value;

  if (previous > max) {
    return E_OS_VALUE;
  }

  if (current >= previous) {
    elapsed = (TickType)(current - previous);
  } else {
    elapsed = (TickType)(max - previous + current + 1U);
  }

  *ElapsedValue = elapsed;
  *Value = current;
  return E_OK;
}

FUNC(StatusType, OS_CODE)
  IncrementCounter
(
  VAR(CounterType, AUTOMATIC) CounterID
)
{
  P2CONST(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb = osEE_get_kernel();
  P2VAR(OsEE_CounterDB, AUTOMATIC, OS_APPL_DATA) p_counter_db;

  if (CounterID >= (CounterType)p_kdb->counter_array_size) {
    return E_OS_ID;
  }

  p_counter_db = (P2VAR(OsEE_CounterDB, AUTOMATIC, OS_APPL_DATA))
    (*p_kdb->p_counter_ptr_array)[CounterID];

  osEE_counter_increment(p_counter_db);
  return E_OK;
}

#endif /* OSEE_HAS_COUNTERS */
