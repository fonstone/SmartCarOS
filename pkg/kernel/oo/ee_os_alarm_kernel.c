/**
 * @file    ee_os_alarm_kernel.c
 * @brief   Kernel behaviour layer for Alarm services.
 */

#include "ee_os_alarm_kernel.h"
#include "ee_os_alarm_api.h"
#include "ee_oo_api_osek.h"


#if (defined(OSEE_HAS_ALARMS))

FUNC(StatusType, OS_CODE) osEE_oo_AlarmSetRelAlarm
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickType, AUTOMATIC) Increment,
  VAR(TickType, AUTOMATIC) Cycle
)
{
  return SetRelAlarm(AlarmID, Increment, Cycle);
}

FUNC(StatusType, OS_CODE) osEE_oo_AlarmSetAbsAlarm
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickType, AUTOMATIC) Start,
  VAR(TickType, AUTOMATIC) Cycle
)
{
  return SetAbsAlarm(AlarmID, Start, Cycle);
}

FUNC(StatusType, OS_CODE) osEE_oo_AlarmGetAlarm
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickRefType, AUTOMATIC) Tick
)
{
  return GetAlarm(AlarmID, Tick);
}

FUNC(StatusType, OS_CODE) osEE_oo_AlarmGetAlarmBase
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(AlarmBaseRefType, AUTOMATIC) Info
)
{
  return GetAlarmBase(AlarmID, Info);
}

FUNC(StatusType, OS_CODE) osEE_oo_AlarmCancelAlarm
(
  VAR(AlarmType, AUTOMATIC) AlarmID
)
{
  return CancelAlarm(AlarmID);
}

#endif /* defined(OSEE_HAS_ALARMS) */
