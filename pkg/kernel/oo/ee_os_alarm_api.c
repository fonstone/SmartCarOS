/**
 * @file    ee_os_alarm_api.c
 * @brief   Public API wrapper layer for Alarm services.
 */

#include "ee_os_alarm_api.h"
#include "ee_os_alarm_kernel.h"

#if (defined(OSEE_HAS_ALARMS))

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmSetRelAlarm)
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickType, AUTOMATIC) Increment,
  VAR(TickType, AUTOMATIC) Cycle
)
{
  return osEE_oo_AlarmSetRelAlarm(AlarmID, Increment, Cycle);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmSetAbsAlarm)
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickType, AUTOMATIC) Start,
  VAR(TickType, AUTOMATIC) Cycle
)
{
  return osEE_oo_AlarmSetAbsAlarm(AlarmID, Start, Cycle);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmGetAlarm)
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickRefType, AUTOMATIC) Tick
)
{
  return osEE_oo_AlarmGetAlarm(AlarmID, Tick);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmGetAlarmBase)
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(AlarmBaseRefType, AUTOMATIC) Info
)
{
  return osEE_oo_AlarmGetAlarmBase(AlarmID, Info);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmCancelAlarm)
(
  VAR(AlarmType, AUTOMATIC) AlarmID
)
{
  return osEE_oo_AlarmCancelAlarm(AlarmID);
}

#endif /* defined(OSEE_HAS_ALARMS) */
