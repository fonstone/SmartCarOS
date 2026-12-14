/**
 * @file    ee_oo_tp.h
 * @brief   SmartCarOs 时序保护（Timing Protection）。
 *
 * 维护每任务执行时间/到达间隔/锁定时间预算，超限统一走
 * osEE_ar_call_protection_error(E_OS_PROTECTION_*)。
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

/** @brief 每任务预算（0 表示不检查）。 */
typedef struct OsEE_TpTaskConfigType_tag {
    uint32_t execution_budget;
    uint32_t arrival_interval;
    uint32_t lock_budget;
} OsEE_TpTaskConfigType;

/** @brief 初始化预算与运行状态。 */
void osEE_tp_init(void);

/** @brief 设置任务预算。 */
StatusType osEE_tp_set_config(TaskType task, uint32_t execution_budget,
                              uint32_t arrival_interval, uint32_t lock_budget);

/** @brief 任务开始（检查到达间隔）。 */
void osEE_tp_task_start(TaskType task);

/** @brief 任务结束（检查执行预算）。 */
void osEE_tp_task_stop(TaskType task);

/** @brief 原语入口：检查当前任务的到达间隔预算。 */
void osEE_tp_handle_interarrival(void);

/** @brief 按任务号执行到达间隔检查（内部/兼容辅助）。 */
void osEE_tp_handle_interarrival_task(TaskType task);

/** @brief 进入/退出锁定区。 */
StatusType osEE_tp_lock(TaskType task);
StatusType osEE_tp_unlock(TaskType task);

/** @brief 周期检查（执行/锁定预算）。 */
void osEE_tp_tick(void);

/** @brief 读取累计执行时间。 */
uint32_t osEE_tp_get_exec_time(TaskType task);

#endif /* OSEE_HAS_TIMING_PROTECTION */

#endif /* OSEE_OO_TP_H */
