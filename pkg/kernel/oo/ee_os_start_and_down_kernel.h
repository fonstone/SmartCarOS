/**
 * @file    ee_os_start_and_down_kernel.h
 * @brief   Kernel behaviour layer prototypes for OS start and shutdown services.
 */

#ifndef OSEE_OS_START_AND_DOWN_KERNEL_H
#define OSEE_OS_START_AND_DOWN_KERNEL_H

#include "ee_os_start_and_down_types_kernel.h"

FUNC(StatusType, OS_CODE) osEE_oo_StartAndDownStartOS
(
  VAR(AppModeType, AUTOMATIC) Mode
);

FUNC(StatusType, OS_CODE) osEE_oo_StartAndDownShutdownOS
(
  VAR(StatusType, AUTOMATIC) Error
);

FUNC(AppModeType, OS_CODE) osEE_oo_StartAndDownGetActiveApplicationMode
(
  void
);

/* Data initialization (reset-time entry, CCB, KDB and Idle task). */
void osEE_kernel_data_init(void);
FUNC(void, OS_CODE) osEE_kernel_data_init_core
(
  VAR(CoreIdType, AUTOMATIC) core_id
);
FUNC(void, OS_CODE) osEE_ccb_data_init
(
  P2VAR(OsEE_CCB, AUTOMATIC, OS_APPL_DATA) p_ccb
);
FUNC(void, OS_CODE) osEE_kcb_data_init(void);
FUNC(void, OS_CODE) osEE_idle_task_init(void);

/* Multicore barrier used by the three-startup-barrier and shutdown flows. */
FUNC(void, OS_CODE) osEE_barrier_init
(
  P2VAR(OsEE_barrier_t, AUTOMATIC, OS_APPL_DATA) p_barrier,
  VAR(CoreNumType, AUTOMATIC)                    core_num
);
FUNC(void, OS_CODE) osEE_sync_cores
(
  P2VAR(OsEE_barrier_t, AUTOMATIC, OS_APPL_DATA) p_barrier
);

/* StartOS / ShutdownOS kernel behaviour. */
FUNC(StatusType, OS_CODE) osEE_StartOS
(
  VAR(AppModeType, AUTOMATIC) Mode
);
FUNC(StatusType, OS_CODE) osEE_ShutdownOS
(
  VAR(StatusType, AUTOMATIC) Error
);
FUNC(void, OS_CODE) osEE_ForceShutdown
(
  VAR(StatusType, AUTOMATIC) Error
);
FUNC(OsEE_bool, OS_CODE) osEE_check_stack_config(void);
FUNC(OsEE_bool, OS_CODE) osEE_check_irq_config(void);
FUNC(void, OS_CODE) osEE_StartOS_checks(void);
FUNC(void, OS_CODE) osEE_StartOS_get_real_mode
(
  VAR(AppModeType, AUTOMATIC) reqMode
);
FUNC(void, OS_CODE) osEE_autostart_all(void);
FUNC(void, OS_CODE) osEE_shutdown_os_extra
(
  VAR(StatusType, AUTOMATIC) Error
);
FUNC(void, OS_CODE) osEE_shutdown_barrier_wait
(
  void
);

/* Ordered shutdown cleanup helpers. */
FUNC(void, OS_CODE) osEE_counter_start_hardware_counters(void);
FUNC(void, OS_CODE) osEE_counter_stop_all(void);
FUNC(void, OS_CODE) osEE_alarm_stop_all(void);
FUNC(void, OS_CODE) osEE_st_stop_all(void);
FUNC(void, OS_CODE) osEE_terminate_all_tasks(void);
FUNC(void, OS_CODE) osEE_release_all_resources(void);
FUNC(void, OS_CODE) osEE_release_all_spinlocks(void);
FUNC(void, OS_CODE) osEE_ioc_init_core(void);
#if defined(OSEE_HAS_PROTECTION_API)
FUNC(void, OS_CODE) osEE_app_shutdown_all
(
  VAR(StatusType, AUTOMATIC) Error
);
#endif /* OSEE_HAS_PROTECTION_API */

/* Idle task, ControlIdle and HAL low-power/shutdown hooks. */
FUNC(void, OS_CODE) osEE_idle_task_func(void);
FUNC(Std_ReturnType, OS_CODE) ControlIdle
(
  VAR(IdleModeType, AUTOMATIC) IdleMode
);
FUNC(void, OS_CODE) osEE_idle_wdg_feed(void);
FUNC(void, OS_CODE) osEE_hal_nop(void);
FUNC(void, OS_CODE) osEE_hal_sleep(void);
FUNC(void, OS_CODE) osEE_cpu_shutdown(void);
FUNC(void, OS_CODE) osEE_hal_start_hardware_counter(void);
FUNC(void, OS_CODE) osEE_hal_stop_hardware_counter(void);

#endif /* OSEE_OS_START_AND_DOWN_KERNEL_H */
