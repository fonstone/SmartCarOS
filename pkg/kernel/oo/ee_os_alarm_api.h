/**
 * @file    ee_os_alarm_api.h
 * @brief   Public API wrapper layer for Alarm services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_ALARM_API_H
#define OSEE_OS_ALARM_API_H

#include "ee_os_alarm_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if (defined(OSEE_HAS_ALARMS))

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmSetRelAlarm)
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickType, AUTOMATIC) Increment,
  VAR(TickType, AUTOMATIC) Cycle
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmSetAbsAlarm)
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickType, AUTOMATIC) Start,
  VAR(TickType, AUTOMATIC) Cycle
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmGetAlarm)
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickRefType, AUTOMATIC) Tick
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmGetAlarmBase)
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(AlarmBaseRefType, AUTOMATIC) Info
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(AlarmCancelAlarm)
(
  VAR(AlarmType, AUTOMATIC) AlarmID
);

#endif /* defined(OSEE_HAS_ALARMS) */

#endif /* OSEE_OS_ALARM_API_H */
