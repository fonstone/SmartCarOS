/**
 * @file    ee_oo_multicore.h
 * @brief   SmartCarOs 多核启动/关机、主从核协调与核状态管理。
 *
 * 提供 StartCore/StartNonAutosarCore/GetNumberOfActivatedCores/
 * ShutdownAllCores；核间信号通过 HAL 钩子落到具体 arch。
 */

#ifndef OSEE_OO_MULTICORE_H
#define OSEE_OO_MULTICORE_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (!defined(OSEE_SINGLECORE))

#include "ee_kernel_types.h"

#ifndef OSEE_CORE_NUMBER
#ifdef OSEE_USED_CORES
#define OSEE_CORE_NUMBER        OSEE_USED_CORES
#elif (defined(OS_CORE_NUM))
#define OSEE_CORE_NUMBER        OS_CORE_NUM
#else
#define OSEE_CORE_NUMBER        4U
#endif /* OSEE_USED_CORES */
#endif /* !OSEE_CORE_NUMBER */

/** @brief 核状态。 */
typedef uint8_t OsEE_CoreStateType;
#define OSEE_CORE_OFF           ((OsEE_CoreStateType)0U)
#define OSEE_CORE_STARTING      ((OsEE_CoreStateType)1U)
#define OSEE_CORE_STARTED       ((OsEE_CoreStateType)2U)
#define OSEE_CORE_SHUTDOWN      ((OsEE_CoreStateType)3U)

/** @brief 初始化核状态（核 0 视为已启动）。 */
void osEE_multicore_init(void);

/** @brief 绑定 KDB::p_ccb_table 到各核 CDB/CCB。 */
void osEE_multicore_bind_cores(void);

/** @brief 初始化单个 CCB 的多核队列与锁。 */
void osEE_multicore_ccb_init(OsEE_CCB *p_ccb);

FUNC(StatusType, OS_CODE) StartCore(CoreIdType CoreID,
                                    P2VAR(StatusType, AUTOMATIC, OS_APPL_DATA)
                                      Status);
FUNC(StatusType, OS_CODE) StartCoreSingle(CoreIdType CoreID);

/* 兼容规范的一参数 StartCore(CoreId) 与 AUTOSAR 两参数形式。 */
#if (!defined(OSEE_STARTCORE_COMPAT))
#define OSEE_STARTCORE_COMPAT
#define OSEE_STARTCORE_SELECT(_1, _2, NAME, ...) NAME
#define StartCore(...) \
  OSEE_STARTCORE_SELECT(__VA_ARGS__, StartCore, StartCoreSingle)(__VA_ARGS__)
#endif /* !OSEE_STARTCORE_COMPAT */

FUNC(StatusType, OS_CODE) StartNonAutosarCore(CoreIdType CoreID);
FUNC(uint8_t, OS_CODE) GetNumberOfActivatedCores(void);
FUNC(void, OS_CODE) ShutdownAllCores(StatusType Error);

/** @brief 读取核状态（调试用）。 */
OsEE_CoreStateType osEE_multicore_get_state(CoreIdType core_id);

/** @brief 从核关机中断入口与关机错误存取。 */
FUNC(void, OS_CODE) osEE_shutdown_isr_handler(void);
StatusType osEE_hal_get_shutdown_error(void);
void osEE_hal_set_shutdown_error(CoreIdType core_id, StatusType error);

/** @brief 调度点/中断退出/空闲任务消费 RPC 与异步动作。 */
void osEE_do_action_async(void);

#endif /* !OSEE_SINGLECORE */

#endif /* OSEE_OO_MULTICORE_H */
