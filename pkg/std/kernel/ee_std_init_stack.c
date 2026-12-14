/**
 * @file    ee_std_init_stack.c
 * @brief   Standard stack initialization implementation.
 */

#include "ee_std_init_stack.h"
#include "ee_kernel_types.h"
#include "ee_std_get_kernel_and_core.h"

void osEE_init_stack(OsEE_stack *p_tos, OsEE_stack *p_bos)
{
  OsEE_stack *p;

  if ((p_tos == NULL) || (p_bos == NULL) || (p_tos >= p_bos)) {
    return;
  }

  for (p = p_tos; p < p_bos; ++p) {
    *p = (OsEE_stack)OSEE_FILL_PATTERN;
  }
  *p_bos = (OsEE_stack)0U;
}

void osEE_init_system_stack(OsEE_stack *p_tos, OsEE_stack *p_bos,
                            const OsEE_stack *p_sp)
{
  OsEE_stack *p;
  OsEE_stack *p_start;

  if ((p_tos == NULL) || (p_bos == NULL) || (p_tos >= p_bos)) {
    return;
  }

  p_start = p_tos;
  if (p_sp != NULL) {
    if ((p_sp > p_tos) && (p_sp < p_bos)) {
      p_start = (OsEE_stack *)(uintptr_t)p_sp;
    } else if (p_sp >= p_bos) {
      p_start = p_bos;
    }
  }

  for (p = p_start; p < p_bos; ++p) {
    *p = (OsEE_stack)OSEE_FILL_PATTERN;
  }
  *p_bos = (OsEE_stack)0U;
}

void osEE_std_init_stack(OsEE_SDB *p_sdb, OsEE_SCB *p_scb)
{
  OsEE_stack *p_bos;
  OsEE_stack *p_tos;

  if ((p_sdb == NULL) || (p_scb == NULL) || (p_sdb->p_bos == NULL)) {
    return;
  }
  if ((p_sdb->stack_size == 0U) ||
      (p_sdb->stack_size == (MemSize)OSEE_SYSTEM_STACK)) {
    return;
  }

  p_bos = (OsEE_stack *)p_sdb->p_bos;
  p_tos = (OsEE_stack *)((uint8_t *)p_bos - p_sdb->stack_size);

  osEE_init_stack(p_tos, p_bos);
  p_scb->stack_usage = (MemSize)0U;
}

void osEE_std_init_stacks(void)
{
  OsEE_KDB *p_kdb = osEE_get_kernel();
  MemSize i;

  if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL)) {
    return;
  }

  for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
    OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];
    OsEE_HDB *p_hdb;

    if (p_tdb == NULL) {
      continue;
    }
    p_hdb = (OsEE_HDB *)&p_tdb->hdb;
    if ((p_hdb->p_sdb == NULL) || (p_hdb->p_scb == NULL)) {
      continue;
    }
    if ((p_tdb->task_type == OSEE_TASK_TYPE_IDLE) ||
        (p_tdb->hdb.p_sdb->stack_size == (MemSize)OSEE_SYSTEM_STACK)) {
      /* The system/Idle stack shares the StartOS stack.  Its active frames
       * must not be overwritten here; only reset the peak accumulator. */
      if (p_tdb->hdb.p_scb != NULL) {
        p_tdb->hdb.p_scb->stack_usage = (MemSize)0U;
      }
    } else {
      osEE_std_init_stack(p_hdb->p_sdb, p_hdb->p_scb);
    }
  }
}
