/**
 * @file    ee_os_scheduler_api.h
 * @brief   Public API wrapper layer for Scheduler internals and activation entry points.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_SCHEDULER_API_H
#define OSEE_OS_SCHEDULER_API_H

#include "ee_os_scheduler_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

FUNC(StatusType, OS_CODE) OSEE_WRAP(SchedulerTaskActivated)
(
  P2VAR(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb,
  P2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA) p_tdb_act,
  CONST(OsEE_bool, AUTOMATIC) is_preemption_point
);

FUNC(OsEE_bool, OS_CODE) OSEE_WRAP(SchedulerTaskPreemptionPoint)
(
  P2VAR(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb,
  P2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb
);

FUNC(void, OS_CODE) OSEE_WRAP(SchedulerTaskRestoreStatus)
(
  P2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA) p_tdb_to
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(SchedulerSchedule)
(
  void
);

#endif /* OSEE_OS_SCHEDULER_API_H */
