/**
 * @file    ee_std_get_kernel_and_core.h
 * @brief   Standard kernel/core descriptor retrieval and locking.
 *
 * This header implements the portable part of the kernel access layer used
 * by kernel/oo.  Architectures only need to provide:
 *   - the global descriptors (KDB/CDB/KCB/CCB or multicore equivalents),
 *   - osEE_get_curr_core_id(),
 *   - the spinlock HAL (osEE_hal_spin_lock/unlock) in multicore builds,
 *   - optionally an OSEE_GET_CURR_CORE_OVERRIDE implementation when the
 *     current core cannot be derived from osEE_get_curr_core_id().
 *
 * Single-core builds compile every lock operation to a no-op.
 */

#ifndef OSEE_STD_GET_KERNEL_AND_CORE_H
#define OSEE_STD_GET_KERNEL_AND_CORE_H

/* Keep the historical guard in sync with architecture wrappers. */
#ifndef OSEE_GET_CURRENT_CORE_H
#define OSEE_GET_CURRENT_CORE_H
#endif

#include "ee_platform_types.h"
#include "ee_hal.h"
#include "ee_kernel_types.h"

#ifndef OSEE_USED_CORES
#define OSEE_USED_CORES 1U
#endif

/* Existing ERIKA descriptors. */
extern OsEE_KDB KDB;
extern OsEE_CDB CDB;
extern OsEE_KCB KCB;
extern OsEE_CCB CCB;

/* SmartCarOs names used in the design appendix. */
#ifndef osEE_kdb_var
#define osEE_kdb_var KDB
#endif
#ifndef osEE_cdb_var
#define osEE_cdb_var CDB
#endif
#ifndef osEE_ccb_var
#define osEE_ccb_var CCB
#endif
#ifndef osEE_kcb_var
#define osEE_kcb_var KCB
#endif

#if ((defined(OSEE_API_DYNAMIC)) || (defined(EE_API_DYNAMIC))) && \
    (defined(OSEE_SINGLECORE))
extern OsEE_TCB tcb_array[OSEE_TASK_ARRAY_SIZE + OSEE_USED_CORES];
extern OsEE_SN  sn_array[OSEE_SN_ARRAY_SIZE];
extern OsEE_TDB tdb_array[OSEE_TASK_ARRAY_SIZE + OSEE_USED_CORES];
extern OsEE_TDB *tdb_ptr_array[OSEE_TASK_ARRAY_SIZE + OSEE_USED_CORES];
#endif

#if (!defined(OSEE_SINGLECORE))
/* Architecture HAL primitives used for kernel/core locks and signals. */
extern void osEE_hal_spin_init_lock(OsEE_spin_lock *p_lock);
extern OsEE_bool osEE_hal_spin_try_lock(OsEE_spin_lock *p_lock);
extern OsEE_bool osEE_hal_try_spin_lock(OsEE_spin_lock *p_lock);
extern void osEE_hal_spin_lock(OsEE_spin_lock *p_lock);
extern void osEE_hal_spin_unlock(OsEE_spin_lock *p_lock);
extern CoreIdType osEE_hal_spin_get_owner(OsEE_spin_lock *p_lock);
extern OsEE_bool osEE_hal_start_core(CoreIdType core_id);
extern void osEE_hal_signal_core(CoreIdType core_id);
extern void osEE_hal_signal_broadcast(void);
extern void osEE_hal_signal_core_rpc(CoreIdType core_id);
extern void osEE_hal_signal_core_shutdown_os(CoreIdType core_id);
extern void osEE_hal_signal_core_terminate_app(CoreIdType core_id);
#endif

OSEE_STATIC_INLINE OsEE_CDB *osEE_get_core(CoreIdType core_id)
{
#if (defined(OSEE_SINGLECORE))
  (void)core_id;
  return &osEE_cdb_var;
#elif (defined(OSEE_GET_CURR_CORE_OVERRIDE))
  extern OsEE_CDB *osEE_get_core_override(CoreIdType core_id);
  if ((core_id < (CoreIdType)OS_CORE_MAX_NUM) &&
      (osEE_kdb_var.p_ccb_table[core_id] != NULL) &&
      (osEE_kdb_var.p_ccb_table[core_id]->p_cdb != NULL) &&
      (((CoreIdType)osEE_kdb_var.p_ccb_table[core_id]->core_id) == core_id)) {
    return (OsEE_CDB *)osEE_kdb_var.p_ccb_table[core_id]->p_cdb;
  }
  return osEE_get_core_override(core_id);
#else
  extern OsEE_CDB osEE_cdb_array[OSEE_USED_CORES];
  if ((core_id < (CoreIdType)OS_CORE_MAX_NUM) &&
      (core_id < (CoreIdType)OSEE_USED_CORES) &&
      (osEE_kdb_var.p_ccb_table[core_id] != NULL) &&
      (osEE_kdb_var.p_ccb_table[core_id]->p_cdb != NULL) &&
      (((CoreIdType)osEE_kdb_var.p_ccb_table[core_id]->core_id) == core_id)) {
    return (OsEE_CDB *)osEE_kdb_var.p_ccb_table[core_id]->p_cdb;
  }
  if (core_id >= (CoreIdType)OSEE_USED_CORES) {
    return NULL;
  }
  return &osEE_cdb_array[core_id];
#endif
}

#if (!defined(OSEE_SINGLECORE))
OSEE_STATIC_INLINE OsEE_CCB *osEE_get_ccb(CoreIdType core_id)
{
  OsEE_CDB *p_cdb;

  if (core_id >= (CoreIdType)OS_CORE_MAX_NUM) {
    return NULL;
  }
  if (osEE_kdb_var.p_ccb_table[core_id] != NULL) {
    return osEE_kdb_var.p_ccb_table[core_id];
  }
  p_cdb = osEE_get_core(core_id);
  return (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
}
#endif /* !OSEE_SINGLECORE */

#if (!defined(OSEE_GET_CURR_CORE_OVERRIDE))
OSEE_STATIC_INLINE OsEE_CDB *osEE_get_curr_core(void)
{
#if (defined(OSEE_SINGLECORE))
  return &osEE_cdb_var;
#else
  return osEE_get_core(osEE_get_curr_core_id());
#endif
}
#else
/* Architecture provides current core lookup from a dedicated register. */
extern OsEE_CDB *osEE_get_curr_core(void);
#endif /* OSEE_GET_CURR_CORE_OVERRIDE */

OSEE_STATIC_INLINE OsEE_KDB *osEE_get_kernel(void)
{
  return &osEE_kdb_var;
}

/* ------------------------------------------------------------------------- */
/* Kernel lock: protects objects shared across cores.                        */
/* ------------------------------------------------------------------------- */
OSEE_STATIC_INLINE void osEE_lock_kernel(void)
{
#if (!defined(OSEE_SINGLECORE))
  osEE_hal_spin_lock((OsEE_spin_lock *)&osEE_kdb_var.p_lock);
#endif
}

OSEE_STATIC_INLINE void osEE_unlock_kernel(void)
{
#if (!defined(OSEE_SINGLECORE))
  osEE_hal_spin_unlock((OsEE_spin_lock *)&osEE_kdb_var.p_lock);
#endif
}

OSEE_STATIC_INLINE OsEE_KDB *osEE_lock_and_get_kernel(void)
{
  osEE_lock_kernel();
  return osEE_get_kernel();
}

/* ------------------------------------------------------------------------- */
/* Core lock: protects per-core RQ/SN/EN pools and CCB.                      */
/* ------------------------------------------------------------------------- */
OSEE_STATIC_INLINE void osEE_lock_core_id(CoreIdType core_id)
{
#if (!defined(OSEE_SINGLECORE))
  OsEE_CDB *p_cdb = osEE_get_core(core_id);
  if ((p_cdb != NULL) && (p_cdb->p_ccb != NULL)) {
    osEE_hal_spin_lock(&p_cdb->p_ccb->core_lock);
  }
#else
  (void)core_id;
#endif
}

OSEE_STATIC_INLINE void osEE_lock_core(OsEE_CDB *const p_cdb)
{
#if (!defined(OSEE_SINGLECORE))
  if ((p_cdb != NULL) && (p_cdb->p_ccb != NULL)) {
    osEE_hal_spin_lock(&p_cdb->p_ccb->core_lock);
  }
#else
  (void)p_cdb;
#endif
}

OSEE_STATIC_INLINE OsEE_CDB *osEE_lock_and_get_core(CoreIdType core_id)
{
  OsEE_CDB *p_cdb = osEE_get_core(core_id);
  osEE_lock_core(p_cdb);
  return p_cdb;
}

OSEE_STATIC_INLINE OsEE_CDB *osEE_lock_and_get_curr_core(void)
{
#if (defined(OSEE_SINGLECORE))
  return osEE_get_curr_core();
#else
  return osEE_lock_and_get_core(osEE_get_curr_core_id());
#endif
}

OSEE_STATIC_INLINE CoreIdType osEE_lock_and_get_curr_core_id(void)
{
#if (defined(OSEE_SINGLECORE))
  return 0U;
#else
  CoreIdType const core_id = osEE_get_curr_core_id();
  osEE_lock_core_id(core_id);
  return core_id;
#endif
}

OSEE_STATIC_INLINE void osEE_unlock_core_id(CoreIdType core_id)
{
#if (!defined(OSEE_SINGLECORE))
  OsEE_CDB *p_cdb = osEE_get_core(core_id);
  if ((p_cdb != NULL) && (p_cdb->p_ccb != NULL)) {
    osEE_hal_spin_unlock(&p_cdb->p_ccb->core_lock);
  }
#else
  (void)core_id;
#endif
}

OSEE_STATIC_INLINE void osEE_unlock_core(OsEE_CDB *const p_cdb)
{
#if (!defined(OSEE_SINGLECORE))
  if ((p_cdb != NULL) && (p_cdb->p_ccb != NULL)) {
    osEE_hal_spin_unlock(&p_cdb->p_ccb->core_lock);
  }
#else
  (void)p_cdb;
#endif
}

OSEE_STATIC_INLINE void osEE_unlock_curr_core(void)
{
#if (!defined(OSEE_SINGLECORE))
  osEE_unlock_core_id(osEE_get_curr_core_id());
#endif
}

#endif /* OSEE_STD_GET_KERNEL_AND_CORE_H */
