/**
 * @file    ee_oo_rpc.h
 * @brief   SmartCarOs 跨核 RPC 与异步动作队列。
 */

#ifndef OSEE_OO_RPC_H
#define OSEE_OO_RPC_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (!defined(OSEE_SINGLECORE))

#include "ee_kernel_types.h"

#ifndef OSEE_RPC_QUEUE_SIZE
#define OSEE_RPC_QUEUE_SIZE     OS_RPC_QUEUE_DEPTH
#endif

/* Compatibility aliases for the historical service names. */
#ifndef OSEE_RPC_ACTIVATE_TASK
#define OSEE_RPC_ACTIVATE_TASK  RPC_SVC_ACTIVATE_TASK
#endif
#ifndef OSEE_RPC_SET_EVENT
#define OSEE_RPC_SET_EVENT      RPC_SVC_SET_EVENT
#endif
#ifndef OSEE_RPC_CLEAR_EVENT
#define OSEE_RPC_CLEAR_EVENT    RPC_SVC_CLEAR_EVENT
#endif
#ifndef OSEE_RPC_TERMINATE_TASK
#define OSEE_RPC_TERMINATE_TASK RPC_SVC_TERMINATE_TASK
#endif
#ifndef OSEE_RPC_GET_TASK_STATE
#define OSEE_RPC_GET_TASK_STATE RPC_SVC_GET_TASK_STATE
#endif

/** @brief 初始化 RPC / 异步动作队列。 */
void osEE_rpc_init(void);

/** @brief 发送 RPC 请求并等待目标核处理（入队成功返回 pending）。 */
StatusType osEE_rpc_request(CoreIdType target_core,
                            OsEE_RpcServiceType service,
                            uint32_t param1, uint32_t param2);

/** @brief 异步投递（兼容历史返回 E_OK，队列满 E_OS_CORE）。 */
StatusType osEE_rpc_request_async(CoreIdType target_core,
                                  OsEE_RpcServiceType service,
                                  uint32_t param1, uint32_t param2);

/** @brief 目标核安全点处理队列（显式 CCB 版本）。 */
void osEE_rpc_handler_ccb(OsEE_CCB *p_ccb);

/** @brief 目标核安全点处理当前核队列。 */
void osEE_rpc_handler_current(void);

/** @brief 规范命名的目标核处理函数（可被函数指针引用）。 */
void osEE_rpc_handler(OsEE_CCB *p_ccb);

/* Supports both osEE_rpc_handler() and osEE_rpc_handler(&ccb). */
#if defined(__GNUC__) || defined(__clang__)
#define OSEE_RPC_HANDLER_CALL_       osEE_rpc_handler_current
#define OSEE_RPC_HANDLER_CALL_1(...) osEE_rpc_handler_ccb(__VA_ARGS__)
#define OSEE_RPC_HANDLER_CAT_(a, b)  a##b
#define osEE_rpc_handler(...) \
  OSEE_RPC_HANDLER_CAT_(OSEE_RPC_HANDLER_CALL_, \
                        __VA_OPT__(1))(__VA_OPT__(__VA_ARGS__))
#else
#define osEE_rpc_handler(...) osEE_rpc_handler_ccb(__VA_ARGS__)
#endif

/** @brief 读取目标核待处理请求数。 */
uint16_t osEE_rpc_get_pending(CoreIdType core_id);

/** @brief 读取目标核最近完成的请求（调试/状态查询）。 */
const OsEE_RpcRequestType *osEE_rpc_get_last_completed(CoreIdType core_id);

/** @brief 异步动作队列操作。 */
void osEE_action_queue_init(OsEE_CCB *p_ccb);
StatusType osEE_action_queue_enqueue(CoreIdType target_core,
                                     OsEE_ActionType type,
                                     uint32_t param1, uint32_t param2);
void osEE_action_queue_consume(OsEE_CCB *p_ccb);

/** @brief 异步跨核服务入口。 */
StatusType ActivateTaskAsyn(TaskType TaskId);
StatusType SetEventAsyn(TaskType TaskId, EventMaskType Mask);
StatusType ClearEventAsyn(TaskType TaskId, EventMaskType Mask);
StatusType TerminateTaskAsyn(TaskType TaskId);

#endif /* !OSEE_SINGLECORE */

#endif /* OSEE_OO_RPC_H */
