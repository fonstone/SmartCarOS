/**
 * @file    ee_os_scheduler_kernel.c
 * @brief   Kernel behaviour layer for Scheduler internals and activation entry points.
 */

#include "ee_os_scheduler_kernel.h"
#include "ee_os_scheduler_api.h"
#include "ee_oo_api_osek.h"
#include "ee_scheduler.h"

FUNC(StatusType, OS_CODE) osEE_oo_SchedulerTaskActivated
(
  P2VAR(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb,
  P2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA) p_tdb_act,
  CONST(OsEE_bool, AUTOMATIC) is_preemption_point
)
{
  return osEE_scheduler_task_activated(p_kdb, p_cdb, p_tdb_act, is_preemption_point);
}

FUNC(OsEE_bool, OS_CODE) osEE_oo_SchedulerTaskPreemptionPoint
(
  P2VAR(OsEE_KDB, AUTOMATIC, OS_APPL_DATA) p_kdb,
  P2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb
)
{
  return osEE_scheduler_task_preemption_point(p_kdb, p_cdb);
}

FUNC(void, OS_CODE) osEE_oo_SchedulerTaskRestoreStatus
(
  P2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA) p_tdb_to
)
{
  osEE_scheduler_task_restore_status(p_ccb, p_tdb_to);
}

FUNC(StatusType, OS_CODE) osEE_oo_SchedulerSchedule
(
  void
)
{
  return Schedule();
}
