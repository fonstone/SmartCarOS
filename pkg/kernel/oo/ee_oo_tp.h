/**
 * @file    ee_oo_tp.h
 * @brief   SmartCarOs timing protection (task/ISR execution, arrival, lock).
 */

#ifndef OSEE_OO_TP_H
#define OSEE_OO_TP_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_TIMING_PROTECTION))

#ifndef OSEE_TP_TASK_NUMBER
#define OSEE_TP_TASK_NUMBER     32U
#endif

#ifndef OSEE_TP_ISR_NUMBER
#define OSEE_TP_ISR_NUMBER      32U
#endif

/* Compatibility aliases for the specification error names. */
#ifndef E_OS_TP_EXECUTION
#define E_OS_TP_EXECUTION       E_OS_PROTECTION_TIME
#endif /* handled in ee_api_types.h when included first */
#ifndef E_OS_TP_ARRIVAL
#define E_OS_TP_ARRIVAL         E_OS_PROTECTION_ARRIVAL
#endif
#ifndef E_OS_TP_LOCK
#define E_OS_TP_LOCK            E_OS_PROTECTION_LOCKED
#endif
#ifndef E_OS_TP_ISR_EXEC
#define E_OS_TP_ISR_EXEC        E_OS_PROTECTION_TIME
#endif

/** @brief Per-task budget configuration kept for API compatibility. */
typedef struct OsEE_TpTaskConfigType_tag {
    uint32_t execution_budget;
    uint32_t arrival_interval;
    uint32_t lock_budget;
} OsEE_TpTaskConfigType;

/** @brief Per-task timing protection control block. */
typedef struct OsEE_TpCtrlType_tag {
    uint32_t execBudgetTicks;
    uint32_t arrivalBudgetTicks;
    uint32_t lockBudgetTicks;

    uint32_t execStartTime;
    uint32_t lastArrivalTime;
    uint32_t lockStartTime;

    uint32_t execUsedMax;
    uint32_t lockUsedMax;
    uint32_t arrivalMin;

    boolean  execTimingActive;
    boolean  lockTimingActive;

    uint32_t execAccum;
    uint32_t lockNesting;
    boolean  execReported;
    boolean  lockReported;
} OsEE_TpCtrlType;

/** @brief Per-ISR timing protection control block. */
typedef struct OsEE_TpIsrType_tag {
    uint32_t execBudgetTicks;
    uint32_t execStartTime;
    uint32_t execUsedMax;
    boolean  active;
    boolean  reported;
} OsEE_TpIsrType;

extern OsEE_TpCtrlType osEE_tp_table[OSEE_TP_TASK_NUMBER];
extern OsEE_TpIsrType osEE_tp_isr_table[OSEE_TP_ISR_NUMBER];

/** @brief Initialize budgets and runtime state. */
void osEE_tp_init(void);

/** @brief Configure task execution/arrival/lock budgets (0 disables). */
StatusType osEE_tp_set_config(TaskType task, uint32_t execution_budget,
                              uint32_t arrival_interval, uint32_t lock_budget);

/** @brief Configure an ISR execution budget (0 disables). */
StatusType osEE_tp_set_isr_config(uint8_t isr_id, uint32_t execution_budget);

/** @brief Task switch-in: arrival check, start execution timing. */
void osEE_tp_task_start(TaskType task);

/** @brief Task switch-out: stop execution timing, update peak, check budget. */
void osEE_tp_task_stop(TaskType task);

/** @brief Primitive entry: check current task arrival interval. */
void osEE_tp_handle_interarrival(void);

/** @brief Per-task arrival check helper. */
void osEE_tp_handle_interarrival_task(TaskType task);

/** @brief Enter/leave a lock section for a specific task. */
StatusType osEE_tp_lock(TaskType task);
StatusType osEE_tp_unlock(TaskType task);

/** @brief Enter/leave a lock section for the current task. */
void osEE_tp_lock_start(void);
void osEE_tp_lock_stop(void);

/** @brief ISR enter/exit budget hooks. */
void osEE_tp_isr_enter(uint8_t isr_id);
void osEE_tp_isr_exit(uint8_t isr_id);

/** @brief Periodic check for active execution/lock/ISR budgets. */
void osEE_tp_tick(void);

/** @brief Query APIs. */
uint32_t osEE_tp_get_exec_time(TaskType task);
uint32_t osEE_tp_get_task_max_exec(TaskType task);
uint32_t osEE_tp_get_task_max_lock(TaskType task);
uint32_t osEE_tp_get_task_min_arrival(TaskType task);
uint32_t osEE_tp_get_isr_max_exec(uint8_t isr_id);

#endif /* OSEE_HAS_TIMING_PROTECTION */

#endif /* OSEE_OO_TP_H */
