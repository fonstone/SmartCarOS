/**
 * @file    ee_std_stack_monitoring.c
 * @brief   Stack monitoring implementation.
 */

#include "ee_std_stack_monitoring.h"
#include "ee_std_get_kernel_and_core.h"

#undef osEE_stack_update_peak

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK))
#include "ee_oo_protection.h"
#endif

#if defined(__GNUC__)
#define OSEE_STACK_WEAK     __attribute__((weak))
#else
#define OSEE_STACK_WEAK
#endif

static OsEE_StackMonitorType osEE_stack_contexts[OSEE_STACK_CONTEXT_NUM];

static uint8_t osEE_stack_usage_percent(MemSize usage, MemSize size)
{
  uint32_t percent;

  if (size == 0U) {
    return 0U;
  }
  percent = (uint32_t)(((uint64_t)usage * (uint64_t)100U) /
                       (uint64_t)size);
  if (percent > 255U) {
    percent = 255U;
  }
  return (uint8_t)percent;
}

static OsEE_bool osEE_stack_check_overflow_sw(const OsEE_stack *p_tos,
                                              const OsEE_stack *p_bos,
                                              const OsEE_stack *sp)
{
  uint32_t i;
  uint32_t available;
  uint32_t check_count;

  if ((p_tos == NULL) || (p_bos == NULL) || (sp == NULL)) {
    return OSEE_TRUE;
  }

  if ((sp < p_tos) || (sp > p_bos)) {
    return OSEE_TRUE;
  }

  available = (uint32_t)(p_bos - p_tos);
  check_count = (available < (uint32_t)OSEE_STACK_CHECK_NUMBER)
                    ? available
                    : (uint32_t)OSEE_STACK_CHECK_NUMBER;
  for (i = 0U; i < check_count; ++i) {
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

void osEE_stack_update_peak_ptr(MemSize *p_peak, const OsEE_stack *p_tos,
                                const OsEE_stack *p_bos,
                                const OsEE_stack *sp)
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

void osEE_stack_update_peak_task(TaskType task_id)
{
  OsEE_KDB *p_kdb = osEE_get_kernel();
  OsEE_TDB *p_tdb;
  OsEE_SDB *p_sdb;
  OsEE_SCB *p_scb;
  OsEE_stack *p_bos;
  OsEE_stack *p_tos;
  const OsEE_stack *p_sp;
  MemSize usage;

  if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL) ||
      (task_id >= (TaskType)p_kdb->tdb_array_size)) {
    return;
  }
  p_tdb = (*p_kdb->p_tdb_ptr_array)[task_id];
  if ((p_tdb == NULL) || (p_tdb->hdb.p_sdb == NULL) ||
      (p_tdb->hdb.p_scb == NULL)) {
    return;
  }
  p_sdb = (OsEE_SDB *)p_tdb->hdb.p_sdb;
  p_scb = (OsEE_SCB *)p_tdb->hdb.p_scb;
  if ((p_sdb->p_bos == NULL) || (p_sdb->stack_size == 0U) ||
      (p_sdb->stack_size == (MemSize)OSEE_SYSTEM_STACK)) {
    return;
  }
  p_bos = (OsEE_stack *)p_sdb->p_bos;
  p_tos = (OsEE_stack *)((uint8_t *)p_bos - p_sdb->stack_size);
  p_sp = (const OsEE_stack *)p_scb->p_tos;
  if (p_sp == NULL) {
    p_sp = p_bos;
  }
  usage = osEE_hal_get_stack_usage(p_tos, p_bos, p_sp);
  if (usage > p_scb->stack_usage) {
    p_scb->stack_usage = usage;
  }
}

MemSize osEE_stack_get_peak(const OsEE_SCB *p_scb)
{
  if (p_scb == NULL) {
    return (MemSize)0U;
  }
  return p_scb->stack_usage;
}

uint8_t osEE_stack_calc_usage(const uint8_t *pStackBase, uint32_t stackSize)
{
  const uint32_t *p;
  uint32_t word_num;
  uint32_t i;
  uint32_t fill_word = (uint32_t)(OSEE_STACK_FILL_PATTERN & 0xFFFFFFFFUL);

  if ((pStackBase == NULL) || (stackSize < 4U)) {
    return 0U;
  }
  p = (const uint32_t *)pStackBase;
  word_num = stackSize / 4U;
  for (i = 0U; i < word_num; ++i) {
    if (p[i] != fill_word) {
      break;
    }
  }
  return (uint8_t)(((word_num - i) * 100U) / word_num);
}

uint8_t osEE_stack_get_peak_percent(TaskType task)
{
  OsEE_KDB *p_kdb = osEE_get_kernel();
  OsEE_TDB *p_tdb;
  OsEE_SDB *p_sdb;
  OsEE_SCB *p_scb;

  if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL) ||
      (task >= (TaskType)p_kdb->tdb_array_size)) {
    return 0U;
  }
  p_tdb = (*p_kdb->p_tdb_ptr_array)[task];
  if ((p_tdb == NULL) || (p_tdb->hdb.p_sdb == NULL) ||
      (p_tdb->hdb.p_scb == NULL)) {
    return 0U;
  }
  p_sdb = (OsEE_SDB *)p_tdb->hdb.p_sdb;
  p_scb = (OsEE_SCB *)p_tdb->hdb.p_scb;
  if ((p_sdb->stack_size == 0U) ||
      (p_sdb->stack_size == (MemSize)OSEE_SYSTEM_STACK)) {
    return 0U;
  }
  return osEE_stack_usage_percent(p_scb->stack_usage, p_sdb->stack_size);
}

uint8_t osEE_stack_get_task_peak_percent(TaskType task)
{
  return osEE_stack_get_peak_percent(task);
}

void osEE_stack_init_context(OsEE_StackContextType type,
                             OsEE_stack *p_tos, OsEE_stack *p_bos)
{
  OsEE_StackMonitorType *p_ctx;

  if (type >= OSEE_STACK_CONTEXT_NUM) {
    return;
  }
  p_ctx = &osEE_stack_contexts[type];
  p_ctx->p_tos = NULL;
  p_ctx->p_bos = NULL;
  p_ctx->peak_bytes = (MemSize)0U;
  p_ctx->peak_percent = 0U;
  p_ctx->overflow = FALSE;
  p_ctx->reported = FALSE;
  if ((p_tos == NULL) || (p_bos == NULL) || (p_tos >= p_bos)) {
    return;
  }
  osEE_stack_init(p_tos, p_bos);
  p_ctx->p_tos = p_tos;
  p_ctx->p_bos = p_bos;
}

void osEE_stack_register_context(OsEE_StackContextType type,
                                 OsEE_stack *p_tos, OsEE_stack *p_bos)
{
  OsEE_StackMonitorType *p_ctx;

  if (type >= OSEE_STACK_CONTEXT_NUM) {
    return;
  }
  p_ctx = &osEE_stack_contexts[type];
  p_ctx->p_tos = NULL;
  p_ctx->p_bos = NULL;
  p_ctx->peak_bytes = (MemSize)0U;
  p_ctx->peak_percent = 0U;
  p_ctx->overflow = FALSE;
  p_ctx->reported = FALSE;
  if ((p_tos == NULL) || (p_bos == NULL) || (p_tos >= p_bos)) {
    return;
  }
  p_ctx->p_tos = p_tos;
  p_ctx->p_bos = p_bos;
}

OsEE_bool osEE_stack_check_context(OsEE_StackContextType type,
                                   const OsEE_stack *sp)
{
  OsEE_StackMonitorType *p_ctx;
  OsEE_bool overflow;
  MemSize usage;
  MemSize size;
  uint8_t percent;

  if ((type >= OSEE_STACK_CONTEXT_NUM) ||
      (osEE_stack_contexts[type].p_tos == NULL) ||
      (osEE_stack_contexts[type].p_bos == NULL)) {
    return OSEE_FALSE;
  }
  p_ctx = &osEE_stack_contexts[type];
  overflow = osEE_stack_check_overflow(p_ctx->p_tos, p_ctx->p_bos, sp);
  if (overflow == OSEE_TRUE) {
    p_ctx->overflow = TRUE;
    if (p_ctx->reported == FALSE) {
      p_ctx->reported = TRUE;
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK))
      (void)osEE_ar_call_protection_error(E_OS_STACKFAULT,
                                          (uint32_t)type,
                                          (uint32_t)(uintptr_t)sp);
#else
      extern void osEE_stack_monitoring_error(OsEE_CCB *p_ccb,
                                              StatusType error);
      osEE_stack_monitoring_error(NULL, E_OS_STACKFAULT);
#endif
    }
    return OSEE_TRUE;
  }

  usage = osEE_hal_get_stack_usage(p_ctx->p_tos, p_ctx->p_bos, sp);
  size = (MemSize)((const uint8_t *)p_ctx->p_bos -
                   (const uint8_t *)p_ctx->p_tos);
  percent = osEE_stack_usage_percent(usage, size);
  if (usage > p_ctx->peak_bytes) {
    p_ctx->peak_bytes = usage;
  }
  if (percent > p_ctx->peak_percent) {
    p_ctx->peak_percent = percent;
  }
  return OSEE_FALSE;
}

MemSize osEE_stack_get_context_peak(OsEE_StackContextType type)
{
  if (type >= OSEE_STACK_CONTEXT_NUM) {
    return (MemSize)0U;
  }
  return osEE_stack_contexts[type].peak_bytes;
}

uint8_t osEE_stack_get_context_peak_percent(OsEE_StackContextType type)
{
  if (type >= OSEE_STACK_CONTEXT_NUM) {
    return 0U;
  }
  return osEE_stack_contexts[type].peak_percent;
}

static OsEE_bool osEE_stack_check_tdb(OsEE_TDB *p_tdb,
                                       OsEE_CCB *p_ccb)
{
  OsEE_HDB *p_hdb;
  OsEE_SDB *p_sdb;
  OsEE_SCB *p_scb;
  OsEE_stack *p_bos;
  OsEE_stack *p_tos;
  const OsEE_stack *p_sp;
  MemSize usage;
  OsEE_bool overflow;

  (void)p_ccb;
  if (p_tdb == NULL) {
    return OSEE_FALSE;
  }
  p_hdb = (OsEE_HDB *)&p_tdb->hdb;
  p_sdb = p_hdb->p_sdb;
  p_scb = p_hdb->p_scb;
  if ((p_sdb == NULL) || (p_scb == NULL) || (p_sdb->p_bos == NULL)) {
    return OSEE_FALSE;
  }
  if ((p_sdb->stack_size == 0U) ||
      (p_sdb->stack_size == (MemSize)OSEE_SYSTEM_STACK)) {
    return OSEE_FALSE;
  }

  p_bos = (OsEE_stack *)p_sdb->p_bos;
  p_tos = (OsEE_stack *)((uint8_t *)p_bos - p_sdb->stack_size);
  p_sp = (const OsEE_stack *)p_scb->p_tos;
  if (p_sp == NULL) {
    if (p_tdb->task_type == OSEE_TASK_TYPE_ISR2) {
      p_sp = (const OsEE_stack *)osEE_get_SP();
    } else {
      p_sp = p_bos;
    }
  }

  overflow = osEE_stack_check_overflow(p_tos, p_bos, p_sp);
  if (overflow == OSEE_TRUE) {
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK))
    (void)osEE_ar_call_protection_error(E_OS_STACKFAULT,
                                        (uint32_t)p_tdb->tid,
                                        (uint32_t)(uintptr_t)p_sp);
#else
    extern void osEE_stack_monitoring_error(OsEE_CCB *p_ccb, StatusType error);
    osEE_stack_monitoring_error(p_ccb, E_OS_STACKFAULT);
#endif
    return OSEE_TRUE;
  }

  usage = osEE_hal_get_stack_usage(p_tos, p_bos, p_sp);
  if (usage > p_scb->stack_usage) {
    p_scb->stack_usage = usage;
  }
  return OSEE_FALSE;
}

void osEE_stack_monitoring_light(OsEE_CCB *p_ccb)
{
  if (p_ccb == NULL) {
    return;
  }
  (void)osEE_stack_check_tdb(p_ccb->p_curr, p_ccb);
}

void osEE_stack_monitoring(OsEE_CCB *p_ccb)
{
  if (p_ccb == NULL) {
    return;
  }
  (void)osEE_stack_check_tdb(p_ccb->p_curr, p_ccb);
}

void osEE_stack_monitoring_all(void)
{
  OsEE_KDB *p_kdb = osEE_get_kernel();
  OsEE_CDB *p_cdb = osEE_get_curr_core();
  OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
  MemSize i;
  OsEE_StackContextType ctx;

  if ((p_kdb != NULL) && (p_kdb->p_tdb_ptr_array != NULL)) {
    for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
      OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];

      if ((p_tdb == NULL) ||
          (p_tdb->task_type == OSEE_TASK_TYPE_IDLE)) {
        continue;
      }
      (void)osEE_stack_check_tdb(p_tdb, p_ccb);
    }
  }
  for (ctx = (OsEE_StackContextType)0;
       ctx < OSEE_STACK_CONTEXT_NUM; ++ctx) {
    if ((osEE_stack_contexts[ctx].p_tos != NULL) &&
        (osEE_stack_contexts[ctx].p_bos != NULL)) {
      (void)osEE_stack_check_context(ctx,
                                     osEE_stack_contexts[ctx].p_tos);
    }
  }
}

void osEE_stack_full_scan(void)
{
  osEE_stack_monitoring_all();
}

#if (!(defined(OSEE_HAS_MEMORY_PROTECTION)) && \
     !(defined(OSEE_HAS_SERVICE_PROTECTION)) && \
     !(defined(OSEE_HAS_PROTECTION_HOOK)))
OSEE_STACK_WEAK void osEE_stack_monitoring_error(OsEE_CCB *p_ccb,
                                                  StatusType error)
{
  (void)p_ccb;
  (void)error;
}
#endif
