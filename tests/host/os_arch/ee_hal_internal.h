/**
 * @file    ee_hal_internal.h
 * @brief   Host OS test HAL hooks for primitives and interrupt state.
 */

#ifndef OSEE_HAL_INTERNAL_H
#define OSEE_HAL_INTERNAL_H

#define OSEE_GET_MSB_INLINE OSEE_STATIC_INLINE

#include "ee_platform_types.h"
#include "ee_compiler.h"
#include "ee_utils.h"
#include "ee_hal.h"
#include "ee_hal_internal_types.h"
#include "ee_std_change_context.h"
#include "ee_kernel_types.h"

extern OsEE_reg osEE_test_begin_primitive(void);
extern void osEE_test_end_primitive(OsEE_reg flags);
extern void osEE_test_disable_irq(void);
extern void osEE_test_enable_irq(void);
extern OsEE_reg osEE_test_suspend_irq(void);
extern void osEE_test_resume_irq(OsEE_reg flags);
extern void osEE_test_set_ipl(TaskPrio virt_prio);
extern OsEE_reg osEE_test_prepare_ipl(OsEE_reg flags, TaskPrio virt_prio);

#if (!defined(OSEE_SINGLECORE))
extern void osEE_hal_spin_init_lock(OsEE_spin_lock *p_lock);
extern OsEE_bool osEE_hal_spin_try_lock(OsEE_spin_lock *p_lock);
extern OsEE_bool osEE_hal_try_spin_lock(OsEE_spin_lock *p_lock);
extern void osEE_hal_spin_lock(OsEE_spin_lock *p_lock);
extern void osEE_hal_spin_unlock(OsEE_spin_lock *p_lock);
extern CoreIdType osEE_hal_spin_get_owner(OsEE_spin_lock *p_lock);
extern void osEE_hal_signal_broadcast(void);
extern void osEE_hal_signal_core(CoreIdType core_id);
extern void osEE_hal_signal_core_shutdown_os(CoreIdType core_id);
extern void osEE_hal_signal_core_rpc(CoreIdType core_id);
extern void osEE_hal_signal_core_terminate_app(CoreIdType core_id);
extern OsEE_bool osEE_hal_start_core(CoreIdType core_id);
#endif /* !OSEE_SINGLECORE */

OSEE_STATIC_INLINE OsEE_reg osEE_hal_begin_nested_primitive(void)
{
    return osEE_test_begin_primitive();
}

OSEE_STATIC_INLINE void osEE_hal_end_nested_primitive(OsEE_reg flags)
{
    osEE_test_end_primitive(flags);
}

OSEE_STATIC_INLINE void osEE_hal_disableIRQ(void)
{
    osEE_test_disable_irq();
}

OSEE_STATIC_INLINE void osEE_hal_enableIRQ(void)
{
    osEE_test_enable_irq();
}

OSEE_STATIC_INLINE OsEE_reg osEE_hal_suspendIRQ(void)
{
    return osEE_test_suspend_irq();
}

OSEE_STATIC_INLINE void osEE_hal_resumeIRQ(OsEE_reg flags)
{
    osEE_test_resume_irq(flags);
}

OSEE_STATIC_INLINE void osEE_hal_set_ipl(TaskPrio virt_prio)
{
    osEE_test_set_ipl(virt_prio);
}

OSEE_STATIC_INLINE OsEE_reg osEE_hal_prepare_ipl(OsEE_reg flags,
                                                 TaskPrio virt_prio)
{
    return osEE_test_prepare_ipl(flags, virt_prio);
}

OSEE_STATIC_INLINE FUNC(void, OS_CODE)
  osEE_change_context_from_isr2_end
(
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_CONST) p_from,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_CONST) p_to
)
{
    osEE_change_context_from_task_end(p_from, p_to);
}

#endif /* OSEE_HAL_INTERNAL_H */
