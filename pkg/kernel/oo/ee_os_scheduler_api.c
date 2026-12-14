/**
 * @file    ee_os_scheduler_api.c
 * @brief   Public API wrapper layer for Scheduler internals and activation entry points.
 */

#include "ee_os_scheduler_api.h"
#include "ee_os_scheduler_kernel.h"

FUNC(StatusType, OS_CODE) OSEE_WRAP(SchedulerTaskActivated)
(
  P2VAR(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb,
  P2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA) p_tdb_act,
  CONST(OsEE_bool, AUTOMATIC) is_preemption_point
)
{
  return osEE_oo_SchedulerTaskActivated(p_kdb, p_cdb, p_tdb_act, is_preemption_point);
}

FUNC(OsEE_bool, OS_CODE) OSEE_WRAP(SchedulerTaskPreemptionPoint)
(
  P2VAR(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb,
  P2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb
)
{
  return osEE_oo_SchedulerTaskPreemptionPoint(p_kdb, p_cdb);
}

FUNC(void, OS_CODE) OSEE_WRAP(SchedulerTaskRestoreStatus)
(
  P2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA) p_tdb_to
)
{
  osEE_oo_SchedulerTaskRestoreStatus(p_ccb, p_tdb_to);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(SchedulerSchedule)
(
  void
)
{
  return osEE_oo_SchedulerSchedule();
}
