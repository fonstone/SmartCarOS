/**
 * @file    ee_hal_internal.h
 * @brief   Cortex-M internal HAL: critical sections, IPL and HAL hooks.
 */

#ifndef OSEE_HAL_INTERNAL_H
#define OSEE_HAL_INTERNAL_H

#define OSEE_GET_MSB_INLINE OSEE_STATIC_INLINE

#include "ee_platform_types.h"
#include "ee_compiler.h"
#include "ee_utils.h"
#include "ee_hal.h"
#include "ee_cortex_m_ipl_hal_internal.h"
#include "ee_hal_internal_types.h"
#include "ee_std_change_context.h"
#include "ee_kernel_types.h"
#include "ee_cortex_m_irq.h"

/*==============================================================================
                            Interrupt Masks
 =============================================================================*/

OSEE_STATIC_INLINE void osEE_hal_disableIRQ(void)
{
    __asm__ volatile ("cpsid i" ::: "memory");
}

OSEE_STATIC_INLINE void osEE_hal_enableIRQ(void)
{
    __asm__ volatile ("cpsie i" ::: "memory");
}

OSEE_STATIC_INLINE OsEE_reg osEE_hal_suspendIRQ(void)
{
    OsEE_reg const flags = osEE_cortex_m_get_primask();
    osEE_hal_disableIRQ();
    return flags;
}

OSEE_STATIC_INLINE void osEE_hal_resumeIRQ(OsEE_reg flags)
{
    osEE_cortex_m_set_primask(flags & OSEE_CORTEX_M_PRIMASK_BIT);
}

/*==============================================================================
                       HAL For Primitives Synchronization
 =============================================================================*/

OSEE_STATIC_INLINE OsEE_reg osEE_hal_begin_nested_primitive(void)
{
    OsEE_reg const basepri = osEE_cortex_m_get_basepri();
    OsEE_reg const primask = osEE_cortex_m_get_primask();

    osEE_hal_disableIRQ();
    return osEE_cortex_m_ipl_encode(basepri, primask);
}

OSEE_STATIC_INLINE void osEE_hal_end_nested_primitive(OsEE_reg flags)
{
    OsEE_reg const basepri = osEE_cortex_m_ipl_basepri(flags);
    OsEE_reg const primask = osEE_cortex_m_ipl_primask(flags);

    __asm__ volatile ("msr basepri, %0" :: "r"(basepri) : "memory");
    osEE_cortex_m_set_primask(primask);
}

/*==============================================================================
                              ISR2 / NVIC helpers
 =============================================================================*/

OSEE_STATIC_INLINE void osEE_hal_enable_isr2(OsEE_isr_src_id source_id)
{
    if (source_id >= OSEE_CORTEX_M_OVERALL_EXC_NUM) {
        osEE_cortex_m_nvic_enable_irq((OsEE_reg)(source_id -
                                                 OSEE_CORTEX_M_OVERALL_EXC_NUM));
    } else {
        osEE_cortex_m_exception_enable(source_id);
    }
}

OSEE_STATIC_INLINE void osEE_hal_disable_isr2(OsEE_isr_src_id source_id)
{
    if (source_id >= OSEE_CORTEX_M_OVERALL_EXC_NUM) {
        osEE_cortex_m_nvic_disable_irq((OsEE_reg)(source_id -
                                                  OSEE_CORTEX_M_OVERALL_EXC_NUM));
    } else {
        osEE_cortex_m_exception_disable(source_id);
    }
}

OSEE_STATIC_INLINE void osEE_hal_clear_pending_isr2(OsEE_isr_src_id source_id)
{
    if (source_id >= OSEE_CORTEX_M_OVERALL_EXC_NUM) {
        osEE_cortex_m_nvic_clear_pending((OsEE_reg)(source_id -
                                                    OSEE_CORTEX_M_OVERALL_EXC_NUM));
    } else {
        osEE_cortex_m_exception_clear_pending(source_id);
    }
}

OSEE_STATIC_INLINE OsEE_bool osEE_hal_is_isr_enabled(OsEE_isr_src_id source_id)
{
    if (source_id >= OSEE_CORTEX_M_OVERALL_EXC_NUM) {
        return osEE_cortex_m_nvic_is_enabled((OsEE_reg)(source_id -
                                                        OSEE_CORTEX_M_OVERALL_EXC_NUM));
    }
    return osEE_cortex_m_exception_is_enabled(source_id);
}

/*==============================================================================
                                Ready Queue
 =============================================================================*/

#if (defined(OSEE_RQ_MULTIQUEUE))
OSEE_STATIC_INLINE MemSize osEE_hal_get_msb(OsEE_rq_mask mask)
{
    MemSize msb;
    MemSize const bits = (MemSize)((sizeof(mask) * CHAR_BIT) - 1U);

    if (mask == 0U) {
        msb = bits + 1U;
    } else if (bits <= 31U) {
        msb = bits - (MemSize)__builtin_clz((unsigned int)mask);
    } else {
        msb = bits - (MemSize)__builtin_clzl((unsigned long)mask);
    }
    return msb;
}
#endif /* OSEE_RQ_MULTIQUEUE */

/*==============================================================================
                              HAL contract hooks
 =============================================================================*/

extern void osEE_cortex_m_int_init(void);
extern void osEE_cortex_m_system_timer_init(void);
extern void osEE_cortex_m_system_timer_handler(void);
extern void osEE_cortex_m_irqstub(OsEE_isr_src_id source_id);
extern void osEE_cortex_m_isr1_stub(OsEE_isr_src_id source_id);
extern void osEE_cortex_m_isr2_stub(TaskType tid);
extern void osEE_cortex_m_change_context_from_isr2_end(OsEE_TDB *p_from,
                                                       OsEE_TDB *p_to);
extern void osEE_cortex_m_configure_isr(OsEE_isr_src_id source_id,
                                        OsEE_isr_prio priority,
                                        OsEE_bool is_enabled);
extern void osEE_cortex_m_register_isr1(OsEE_isr_src_id source_id,
                                        OsEE_void_cb p_handler);
extern void osEE_cortex_m_register_isr2(OsEE_isr_src_id source_id,
                                        TaskType tid);

extern void osEE_cortex_m_trigger_pend_sv(void);

#if (defined(OSEE_HAS_TIMING_PROTECTION))
extern void osEE_curr_task_time_pause(void);
extern void osEE_curr_task_time_resume(void);
extern void osEE_do_action_async(void);
extern void osEE_cortex_m_early_preemption_check(void);
#endif /* OSEE_HAS_TIMING_PROTECTION */

#if (!defined(OSEE_SINGLECORE))
extern void osEE_hal_signal_broadcast(void);
extern void osEE_hal_signal_core(CoreIdType core_id);
extern void osEE_hal_signal_core_shutdown_os(CoreIdType core_id);
extern void osEE_hal_signal_core_terminate_app(CoreIdType core_id);
extern void osEE_hal_signal_core_rpc(CoreIdType core_id);
extern OsEE_bool osEE_hal_start_core(CoreIdType core_id);
extern void osEE_hal_spin_init_lock(OsEE_spin_lock *p_lock);
extern OsEE_bool osEE_hal_try_spin_lock(OsEE_spin_lock *p_lock);
extern OsEE_bool osEE_hal_spin_try_lock(OsEE_spin_lock *p_lock);
extern void osEE_hal_spin_lock(OsEE_spin_lock *p_lock);
extern void osEE_hal_spin_unlock(OsEE_spin_lock *p_lock);
extern CoreIdType osEE_hal_spin_get_owner(OsEE_spin_lock *p_lock);
#endif /* !OSEE_SINGLECORE */

OSEE_STATIC_INLINE FUNC(void, OS_CODE)
    osEE_change_context_from_isr2_end
(
    P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_CONST) p_from,
    P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_CONST) p_to
)
{
    osEE_cortex_m_change_context_from_isr2_end(p_from, p_to);
}

#endif /* OSEE_HAL_INTERNAL_H */
