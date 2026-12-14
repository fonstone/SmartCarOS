/**
 * @file    ee_oo_rpc.c
 * @brief   跨核 RPC 实现：请求队列 + 有界握手 + 安全点分发。
 */

#include "ee_oo_rpc.h"

#if (!defined(OSEE_SINGLECORE))

#include "ee_oo_multicore.h"
#include "ee_hal.h"
#include "ee_oo_api_osek.h"

#define OSEE_RPC_WAIT_LIMIT     ((uint32_t)100000UL)

static OsEE_RpcRequestType osEE_rpc_queue[OSEE_CORE_NUMBER][OSEE_RPC_QUEUE_SIZE];
static volatile uint8_t osEE_rpc_head[OSEE_CORE_NUMBER];
static volatile uint8_t osEE_rpc_tail[OSEE_CORE_NUMBER];

#if defined(__GNUC__)
#define OSEE_RPC_WEAK   __attribute__((weak))
#else
#define OSEE_RPC_WEAK
#endif

OSEE_RPC_WEAK void osEE_rpc_hal_signal_core(CoreIdType target_core)
{
    (void)target_core;
}

/**
 * @brief  入队一个请求。
 */
static StatusType osEE_rpc_enqueue(CoreIdType target_core,
                                   OsEE_RpcServiceType service,
                                   uint16_t param1, uint32_t param2)
{
    uint8_t next;
    OsEE_RpcRequestType *request;

    next = (uint8_t)((osEE_rpc_head[target_core] + 1U) % OSEE_RPC_QUEUE_SIZE);
    if (next == osEE_rpc_tail[target_core]) {
        return E_OS_CORE;
    }

    request = &osEE_rpc_queue[target_core][osEE_rpc_head[target_core]];
    request->service = service;
    request->param1 = param1;
    request->param2 = param2;
    request->used = 1U;

    osEE_rpc_head[target_core] = next;
    osEE_rpc_hal_signal_core(target_core);
    return E_OK;
}

void osEE_rpc_init(void)
{
    CoreIdType core;
    uint8_t i;

    for (core = 0U; core < (CoreIdType)OSEE_CORE_NUMBER; ++core) {
        osEE_rpc_head[core] = 0U;
        osEE_rpc_tail[core] = 0U;
        for (i = 0U; i < OSEE_RPC_QUEUE_SIZE; ++i) {
            osEE_rpc_queue[core][i].used = 0U;
        }
    }
}

StatusType osEE_rpc_request(CoreIdType target_core, OsEE_RpcServiceType service,
                            uint16_t param1, uint32_t param2)
{
    OsEE_RpcRequestType *request;
    uint32_t wait;

    if (target_core >= (CoreIdType)OSEE_CORE_NUMBER) {
        return E_OS_ID;
    }
    if (target_core == osEE_get_curr_core_id()) {
        return E_OS_CORE;
    }

    if (osEE_rpc_enqueue(target_core, service, param1, param2) != E_OK) {
        return E_OS_CORE;
    }

    request = &osEE_rpc_queue[target_core][
        (uint8_t)((osEE_rpc_head[target_core] + OSEE_RPC_QUEUE_SIZE - 1U) %
                  OSEE_RPC_QUEUE_SIZE)];

    for (wait = 0U; wait < OSEE_RPC_WAIT_LIMIT; ++wait) {
        if (request->used == 0U) {
            return E_OK;
        }
    }
    return E_OS_SYS_RPC_REQUEST_PENDING;
}

StatusType osEE_rpc_request_async(CoreIdType target_core,
                                  OsEE_RpcServiceType service,
                                  uint16_t param1, uint32_t param2)
{
    if (target_core >= (CoreIdType)OSEE_CORE_NUMBER) {
        return E_OS_ID;
    }
    if (target_core == osEE_get_curr_core_id()) {
        return E_OS_CORE;
    }
    return osEE_rpc_enqueue(target_core, service, param1, param2);
}

void osEE_rpc_handler(void)
{
    CoreIdType core = osEE_get_curr_core_id();
    OsEE_RpcRequestType *request;

    while (osEE_rpc_tail[core] != osEE_rpc_head[core]) {
        request = &osEE_rpc_queue[core][osEE_rpc_tail[core]];

        switch (request->service) {
        case OSEE_RPC_ACTIVATE_TASK:
            (void)ActivateTask((TaskType)request->param1);
            break;
        case OSEE_RPC_SET_EVENT:
            (void)SetEvent((TaskType)request->param1,
                           (EventMaskType)request->param2);
            break;
        case OSEE_RPC_GET_TASK_STATE:
            (void)GetTaskState((TaskType)request->param1,
                               (TaskStateRefType)(OsEE_addr)request->param2);
            break;
        default:
            break;
        }

        request->used = 0U;
        osEE_rpc_tail[core] = (uint8_t)((osEE_rpc_tail[core] + 1U) %
                                        OSEE_RPC_QUEUE_SIZE);
    }
}

uint16_t osEE_rpc_get_pending(CoreIdType core_id)
{
    if (core_id >= (CoreIdType)OSEE_CORE_NUMBER) {
        return 0U;
    }
    return (uint16_t)((osEE_rpc_head[core_id] + OSEE_RPC_QUEUE_SIZE -
                       osEE_rpc_tail[core_id]) % OSEE_RPC_QUEUE_SIZE);
}

#endif /* !OSEE_SINGLECORE */
