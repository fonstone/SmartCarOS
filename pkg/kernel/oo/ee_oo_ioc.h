/**
 * @file    ee_oo_ioc.h
 * @brief   SmartCarOs 核间通信（Inter-OS-Application Communication）。
 *
 * 每个 IOC 通道维护一个固定深度环形队列，发送/接收在临界区内完成；
 * 以 OSEE_HAS_IOC 门控。
 */

#ifndef OSEE_OO_IOC_H
#define OSEE_OO_IOC_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_IOC))

/** @brief IOC 通道号。 */
typedef uint16_t IocChannelType;

#ifndef OSEE_IOC_CHANNEL_NUMBER
#define OSEE_IOC_CHANNEL_NUMBER     8U
#endif
#ifndef OSEE_IOC_MESSAGE_SIZE
#define OSEE_IOC_MESSAGE_SIZE       32U
#endif
#ifndef OSEE_IOC_RING_DEPTH
#define OSEE_IOC_RING_DEPTH         4U
#endif

/** @brief 通道统计。 */
typedef struct OsEE_IocStatusType_tag {
    uint32_t sent;
    uint32_t received;
    uint32_t dropped;
    uint16_t pending;
} OsEE_IocStatusType;

/** @brief 初始化所有通道。 */
void osEE_ioc_init(void);

/**
 * @brief  发送一条消息。
 * @return E_OK / E_OS_ID / E_OS_VALUE / E_OS_LIMIT（队列满）。
 */
StatusType osEE_ioc_send(IocChannelType channel, const void *data, uint16_t length);

/**
 * @brief  接收一条消息。
 * @return E_OK / E_OS_ID / E_OS_NOFUNC（空）/ E_OS_VALUE。
 */
StatusType osEE_ioc_receive(IocChannelType channel, void *data, uint16_t capacity,
                            uint16_t *length);

/** @brief  读取通道统计。 */
StatusType osEE_ioc_get_status(IocChannelType channel, OsEE_IocStatusType *status);

/** @brief  清空通道。 */
StatusType osEE_ioc_flush(IocChannelType channel);

/* AUTOSAR 风格薄封装。 */
FUNC(StatusType, OS_CODE) IocSend(IocChannelType channel, const void *data,
                                  uint16_t length);
FUNC(StatusType, OS_CODE) IocReceive(IocChannelType channel, void *data,
                                     uint16_t capacity, uint16_t *length);

#endif /* OSEE_HAS_IOC */

#endif /* OSEE_OO_IOC_H */
