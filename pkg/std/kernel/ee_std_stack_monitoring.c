/**
 * @file    ee_std_stack_monitoring.c
 * @brief   Stack monitoring implementation.
 */

#include "ee_std_stack_monitoring.h"
#include "ee_std_get_kernel_and_core.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
#include "ee_oo_protection.h"
#endif

#if defined(__GNUC__)
#define OSEE_STACK_WEAK     __attribute__((weak))
#else
#define OSEE_STACK_WEAK
#endif

static OsEE_bool osEE_stack_check_overflow_sw(const OsEE_stack *p_tos,
                                              const OsEE_stack *p_bos,
                                              const OsEE_stack *sp)
{
  uint32_t i;

  if ((p_tos == NULL) || (p_bos == NULL) || (sp == NULL)) {
    return OSEE_TRUE;
  }

  if ((sp < p_tos) || (sp > p_bos)) {
    return OSEE_TRUE;
  }

  for (i = 0U; i < OSEE_STACK_CHECK_NUMBER; ++i) {
    if (p_tos[i] != (OsEE_stack)OSEE_FILL_PATTERN) {
      return OSEE_TRUE;
    }
  }
  return OSEE_FALSE;
}

void osEE_stack_init(OsEE_stack *p_tos, OsEE_stack *p_bos)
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

OsEE_bool osEE_stack_check_overflow(const OsEE_stack *p_tos,
                                    const OsEE_stack *p_bos,
                                    const OsEE_stack *sp)
{
#if (defined(OSEE_STACK_CHECK_OVERFLOW_OVERRIDE))
  return osEE_hal_stack_check_overflow(p_tos, p_bos, sp);
#else
  return osEE_stack_check_overflow_sw(p_tos, p_bos, sp);
#endif
}

#if (!defined(OSEE_STACK_CHECK_OVERFLOW_OVERRIDE))
OSEE_STACK_WEAK OsEE_bool osEE_hal_stack_check_overflow(
  const OsEE_stack *p_tos, const OsEE_stack *p_bos, const OsEE_stack *sp)
{
  return osEE_stack_check_overflow_sw(p_tos, p_bos, sp);
}
#endif /* !OSEE_STACK_CHECK_OVERFLOW_OVERRIDE */

MemSize osEE_stack_get_usage(const OsEE_stack *p_tos,
                             const OsEE_stack *p_bos,
                             const OsEE_stack *sp)
{
  const OsEE_stack *p;

  if ((p_tos == NULL) || (p_bos == NULL) || (sp == NULL) ||
      (p_tos >= p_bos)) {
    return (MemSize)0U;
  }

  /* Scan from the low boundary towards the base until the first word that
   * is no longer the sentinel; that is the deepest point ever touched. */
  for (p = p_tos; p < p_bos; ++p) {
    if (*p != (OsEE_stack)OSEE_FILL_PATTERN) {
      break;
    }
  }

  if (p == p_tos) {
    if ((sp >= p_tos) && (sp <= p_bos)) {
      return (MemSize)((const uint8_t *)p_bos - (const uint8_t *)sp);
    }
    return (MemSize)((const uint8_t *)p_bos - (const uint8_t *)p_tos);
  }

  return (MemSize)((const uint8_t *)p_bos - (const uint8_t *)p);
}

OSEE_STACK_WEAK MemSize osEE_hal_get_stack_usage(
  const OsEE_stack *p_tos, const OsEE_stack *p_bos, const OsEE_stack *sp)
{
  return osEE_stack_get_usage(p_tos, p_bos, sp);
}

void osEE_stack_update_peak(MemSize *p_peak, const OsEE_stack *p_tos,
                            const OsEE_stack *p_bos, const OsEE_stack *sp)
{
  MemSize usage;

  if (p_peak == NULL) {
    return;
  }

  usage = osEE_stack_get_usage(p_tos, p_bos, sp);
  if (usage > *p_peak) {
    *p_peak = usage;
  }
}

MemSize osEE_stack_get_peak(const OsEE_SCB *p_scb)
{
  if (p_scb == NULL) {
    return (MemSize)0U;
  }
  return p_scb->stack_usage;
}

void osEE_stack_monitoring(OsEE_CCB *p_ccb)
{
  OsEE_TDB *p_tdb;
  OsEE_HDB *p_hdb;
  OsEE_SDB *p_sdb;
  OsEE_SCB *p_scb;
  OsEE_stack *p_bos;
  OsEE_stack *p_tos;
  const OsEE_stack *p_sp;
  MemSize usage;
  OsEE_bool overflow;

  if (p_ccb == NULL) {
    return;
  }

  p_tdb = p_ccb->p_curr;
  if (p_tdb == NULL) {
    return;
  }
  p_hdb = (OsEE_HDB *)&p_tdb->hdb;
  p_sdb = p_hdb->p_sdb;
  p_scb = p_hdb->p_scb;
  if ((p_sdb == NULL) || (p_scb == NULL) || (p_sdb->p_bos == NULL)) {
    return;
  }
  if ((p_sdb->stack_size == 0U) ||
      (p_sdb->stack_size == (MemSize)OSEE_SYSTEM_STACK)) {
    return;
  }

  p_bos = (OsEE_stack *)p_sdb->p_bos;
  p_tos = (OsEE_stack *)((uint8_t *)p_bos - p_sdb->stack_size);
  /* In ERIKA the SCB stores the saved stack pointer; use it as SP so the
   * check also works before the architecture has switched physical SP. */
  p_sp = (const OsEE_stack *)p_scb->p_tos;
  if (p_sp == NULL) {
    p_sp = (const OsEE_stack *)osEE_get_SP();
  }

  overflow = osEE_stack_check_overflow(p_tos, p_bos, p_sp);
  if (overflow == OSEE_TRUE) {
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
    (void)osEE_ar_call_protection_error(E_OS_STACKFAULT);
#else
    extern void osEE_stack_monitoring_error(OsEE_CCB *p_ccb, StatusType error);
    osEE_stack_monitoring_error(p_ccb, E_OS_STACKFAULT);
#endif
    return;
  }

  usage = osEE_hal_get_stack_usage(p_tos, p_bos, p_sp);
  if (usage > p_scb->stack_usage) {
    p_scb->stack_usage = usage;
  }
}

#if (!(defined(OSEE_HAS_MEMORY_PROTECTION)) && \
     !(defined(OSEE_HAS_SERVICE_PROTECTION)))
OSEE_STACK_WEAK void osEE_stack_monitoring_error(OsEE_CCB *p_ccb,
                                                  StatusType error)
{
  (void)p_ccb;
  (void)error;
}
#endif
