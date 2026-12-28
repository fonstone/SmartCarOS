/* ###*B*###
 * Erika Enterprise, version 3
 * 
 * Copyright (C) 2017 Evidence s.r.l.
 * 
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License, version 2, for more details.
 * 
 * You should have received a copy of the GNU General Public License,
 * version 2, along with this program; if not, see
 * <https://www.gnu.org/licenses/old-licenses/gpl-2.0.html >.
 * 
 * This program is distributed to you subject to the following
 * clarifications and special exceptions to the GNU General Public
 * License, version 2.
 * 
 * THIRD PARTIES' MATERIALS
 * 
 * Certain materials included in this library are provided by third
 * parties under licenses other than the GNU General Public License. You
 * may only use, copy, link to, modify and redistribute this library
 * following the terms of license indicated below for third parties'
 * materials.
 * 
 * In case you make modified versions of this library which still include
 * said third parties' materials, you are obligated to grant this special
 * exception.
 * 
 * The complete list of Third party materials allowed with ERIKA
 * Enterprise version 3, together with the terms and conditions of each
 * license, is present in the file THIRDPARTY.TXT in the root of the
 * project.
 * ###*E*### */

/** \file   ee_std_change_context.c
 *  \brief  Standard Change Context Implementation.
 *
 *  This files contains the definition of a set of standard internals functions
 *  used to perform context switch.
 *
 *  \note TO BE DOCUMENTED!!!
 *
 *  \author Errico Guidieri
 *  \date   2016
 */
#include "ee_internal.h"

#if (!defined(OSEE_SINGLECORE))
#if defined(__GNUC__)
#define OSEE_STD_MC_WEAK __attribute__((weak))
#else
#define OSEE_STD_MC_WEAK
#endif

/* Portable CDB array fallback; SoC/port or tests may provide a strong one. */
OSEE_STD_MC_WEAK OsEE_CDB osEE_cdb_array[OSEE_USED_CORES];

/* Portable spinlock defaults.  The lock word encodes owner core (bits 31..24,
 * zero means free) and recursion depth (bits 23..0) so that nested core/kernel
 * lock acquisitions from the same core do not self-deadlock. */
OSEE_STD_MC_WEAK void osEE_hal_spin_init_lock(OsEE_spin_lock *p_lock)
{
  if (p_lock != NULL) {
    __atomic_store_n(p_lock, 0U, __ATOMIC_RELEASE);
  }
}

static uint32_t osEE_std_spin_owner_tag(CoreIdType core_id)
{
  return (((uint32_t)core_id + 1UL) << 24U);
}

OSEE_STD_MC_WEAK OsEE_bool osEE_hal_spin_try_lock(OsEE_spin_lock *p_lock)
{
  uint32_t expected;
  uint32_t owner;
  CoreIdType const core_id = osEE_get_curr_core_id();

  if (p_lock == NULL) {
    return OSEE_FALSE;
  }
  owner = osEE_std_spin_owner_tag(core_id);
  expected = __atomic_load_n(p_lock, __ATOMIC_ACQUIRE);
  if ((expected & 0xFF000000UL) == owner) {
    uint32_t depth = expected & 0x00FFFFFFUL;
    if (depth < 0x00FFFFFFUL) {
      uint32_t next = owner | (depth + 1U);
      return (__atomic_compare_exchange_n(p_lock, &expected, next, 0,
               __ATOMIC_ACQUIRE, __ATOMIC_RELAXED) != 0) ? OSEE_TRUE
                                                         : OSEE_FALSE;
    }
    return OSEE_FALSE;
  }
  expected = 0U;
  if (__atomic_compare_exchange_n(p_lock, &expected, owner | 1U, 0,
          __ATOMIC_ACQUIRE, __ATOMIC_RELAXED) != 0) {
    return OSEE_TRUE;
  }
  return OSEE_FALSE;
}

OSEE_STD_MC_WEAK OsEE_bool osEE_hal_try_spin_lock(OsEE_spin_lock *p_lock)
{
  return osEE_hal_spin_try_lock(p_lock);
}

OSEE_STD_MC_WEAK void osEE_hal_spin_lock(OsEE_spin_lock *p_lock)
{
  if (p_lock == NULL) {
    return;
  }
  while (osEE_hal_spin_try_lock(p_lock) == OSEE_FALSE) {
    /* Spin until acquired. */
  }
}

OSEE_STD_MC_WEAK void osEE_hal_spin_unlock(OsEE_spin_lock *p_lock)
{
  uint32_t value;
  uint32_t owner;
  CoreIdType const core_id = osEE_get_curr_core_id();

  if (p_lock == NULL) {
    return;
  }
  owner = osEE_std_spin_owner_tag(core_id);
  value = __atomic_load_n(p_lock, __ATOMIC_ACQUIRE);
  if ((value & 0xFF000000UL) != owner) {
    return;
  }
  while (value != 0U) {
    uint32_t depth = value & 0x00FFFFFFUL;
    uint32_t next = (depth > 1U) ? (owner | (depth - 1U)) : 0U;
    if (__atomic_compare_exchange_n(p_lock, &value, next, 0,
            __ATOMIC_RELEASE, __ATOMIC_RELAXED) != 0) {
      break;
    }
  }
}

OSEE_STD_MC_WEAK CoreIdType osEE_hal_spin_get_owner(OsEE_spin_lock *p_lock)
{
  uint32_t value;

  if (p_lock == NULL) {
    return OSEE_CORE_ID_INVALID;
  }
  value = __atomic_load_n(p_lock, __ATOMIC_ACQUIRE);
  if ((value & 0xFF000000UL) == 0U) {
    return OSEE_CORE_ID_INVALID;
  }
  return (CoreIdType)(((value >> 24U) & 0xFFU) - 1U);
}

OSEE_STD_MC_WEAK OsEE_bool osEE_hal_start_core(CoreIdType core_id)
{
  (void)core_id;
  return OSEE_TRUE;
}

OSEE_STD_MC_WEAK void osEE_hal_signal_core(CoreIdType core_id)
{
  (void)core_id;
}

OSEE_STD_MC_WEAK void osEE_hal_signal_broadcast(void)
{
}

OSEE_STD_MC_WEAK void osEE_hal_signal_core_rpc(CoreIdType core_id)
{
  (void)core_id;
}

OSEE_STD_MC_WEAK void osEE_hal_signal_core_shutdown_os(CoreIdType core_id)
{
  (void)core_id;
}

OSEE_STD_MC_WEAK void osEE_hal_signal_core_terminate_app(CoreIdType core_id)
{
  (void)core_id;
}
#endif /* !OSEE_SINGLECORE */

#if (!defined(OSEE_KERNEL_CHANGE_CONTEXT_FROM_RUNNING_OVERRIDE))
FUNC(void, OS_CODE)
  osEE_change_context_from_running
(
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_CONST) p_from,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_CONST) p_to
)
{
  CONSTP2VAR(OsEE_TCB, AUTOMATIC, OS_APPL_DATA) p_to_tcb  = p_to->p_tcb;
  CONST(TaskStateType, AUTOMATIC)     status_prev_running = p_to_tcb->status;

  osEE_task_time_stop((OsEE_TDB *)p_from);
  p_to_tcb->status = OSEE_TASK_RUNNING;

  if (status_prev_running == OSEE_TASK_READY_STACKED) {
    osEE_hal_save_ctx_and_restore_ctx(p_to, p_to->hdb.p_scb,
      p_from->hdb.p_scb);
  } else {
    osEE_hal_save_ctx_and_ready2stacked(p_to, p_to->hdb.p_scb,
      p_from->hdb.p_scb);
  }
}
#endif /* !OSEE_KERNEL_CHANGE_CONTEXT_FROM_RUNNING_OVERRIDE */

FUNC(void, OS_CODE)
  osEE_change_context_from_task_end
(
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_CONST) p_from,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_CONST) p_to
)
{
  CONSTP2VAR(OsEE_TCB, AUTOMATIC, OS_APPL_DATA) p_to_tcb  = p_to->p_tcb;
  CONST(TaskStateType, AUTOMATIC)     status_prev_running = p_to_tcb->status;

  p_to_tcb->status = OSEE_TASK_RUNNING;

  if (status_prev_running == OSEE_TASK_READY_STACKED) {
    osEE_hal_restore_ctx(p_to, p_to->hdb.p_scb);
  } else {
    osEE_hal_ready2stacked(p_to, p_to->hdb.p_scb);
  }
  /* STD Implementation do not use p_from here, but I cannot assure
     that any implementation won't do that */
  (void)p_from;
}

FUNC(void, OS_CODE)
  osEE_idle_task_terminate
(
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA) p_idle_tdb
)
{
  VAR(OsEE_CTX, AUTOMATIC)                      *p_ctx;
  OsEE_SDB                                      *p_sdb;
  OsEE_SCB                                      *p_scb;
  OsEE_CTX                                      *p_bos;
  OsEE_CTX                                      *p_tos;

  if (p_idle_tdb == NULL) {
    return;
  }
  p_sdb = p_idle_tdb->hdb.p_sdb;
  p_scb = p_idle_tdb->hdb.p_scb;
  if ((p_sdb == NULL) || (p_scb == NULL)) {
    return;
  }

  p_bos = p_sdb->p_bos;
  p_tos = p_scb->p_tos;
  (void)p_ctx;

#if (defined(OSEE_STD_NO_CTX_CHAIN))
  /* Cortex-M frames do not store an ERIKA p_ctx chain. */
  (void)p_ctx;
  (void)p_bos;
  (void)p_tos;
#else
  do {
    p_ctx = p_tos;
    p_tos = p_tos->p_ctx;
  } while ((p_tos != NULL) && (p_tos != p_bos));

  /* Unwind the stack until the last context*/
  p_scb->p_tos = p_ctx;
#endif

  osEE_hal_restore_ctx(p_idle_tdb, p_scb);
}

