/**
 * @file    ee_os_alarm_kernel.h
 * @brief   Kernel behaviour layer prototypes for Alarm services.
 */

#ifndef OSEE_OS_ALARM_KERNEL_H
#define OSEE_OS_ALARM_KERNEL_H

#include "ee_os_alarm_types_kernel.h"

#if (defined(OSEE_HAS_ALARMS))

FUNC(StatusType, OS_CODE) osEE_oo_AlarmSetRelAlarm
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickType, AUTOMATIC) Increment,
  VAR(TickType, AUTOMATIC) Cycle
);

FUNC(StatusType, OS_CODE) osEE_oo_AlarmSetAbsAlarm
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickType, AUTOMATIC) Start,
  VAR(TickType, AUTOMATIC) Cycle
);

FUNC(StatusType, OS_CODE) osEE_oo_AlarmGetAlarm
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(TickRefType, AUTOMATIC) Tick
);

FUNC(StatusType, OS_CODE) osEE_oo_AlarmGetAlarmBase
(
  VAR(AlarmType, AUTOMATIC) AlarmID,
  VAR(AlarmBaseRefType, AUTOMATIC) Info
);

FUNC(StatusType, OS_CODE) osEE_oo_AlarmCancelAlarm
(
  VAR(AlarmType, AUTOMATIC) AlarmID
);

#endif /* defined(OSEE_HAS_ALARMS) */

#endif /* OSEE_OS_ALARM_KERNEL_H */
