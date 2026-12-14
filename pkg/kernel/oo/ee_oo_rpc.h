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

#ifndef OSEE_RPC_QUEUE_SIZE
#define OSEE_RPC_QUEUE_SIZE     8U
#endif

/** @brief RPC 服务号。 */
typedef uint8_t OsEE_RpcServiceType;
#define OSEE_RPC_ACTIVATE_TASK  ((OsEE_RpcServiceType)0U)
#define OSEE_RPC_SET_EVENT      ((OsEE_RpcServiceType)1U)
#define OSEE_RPC_GET_TASK_STATE ((OsEE_RpcServiceType)2U)

/** @brief RPC 请求项。 */
typedef struct OsEE_RpcRequestType_tag {
    OsEE_RpcServiceType service;
    uint16_t            param1;
    uint32_t            param2;
    volatile uint8_t    used;
} OsEE_RpcRequestType;

/** @brief 初始化 RPC 队列。 */
void osEE_rpc_init(void);

/** @brief 发送 RPC 请求并等待目标核处理（有界忙等）。 */
StatusType osEE_rpc_request(CoreIdType target_core, OsEE_RpcServiceType service,
                            uint16_t param1, uint32_t param2);

/** @brief 异步投递（不等待）。 */
StatusType osEE_rpc_request_async(CoreIdType target_core,
                                  OsEE_RpcServiceType service,
                                  uint16_t param1, uint32_t param2);

/** @brief 目标核安全点处理队列。 */
void osEE_rpc_handler(void);

/** @brief 读取目标核待处理请求数。 */
uint16_t osEE_rpc_get_pending(CoreIdType core_id);

#endif /* !OSEE_SINGLECORE */

#endif /* OSEE_OO_RPC_H */
