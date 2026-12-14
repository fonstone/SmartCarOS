/**
 * @file    Lin.h
 * @brief   SmartCarOs LIN 驱动（LIN Driver）。
 *
 * 提供 4 个 LIN 通道的帧发送队列；物理发送通过弱符号 HAL
 * Lin_Hal_Send 交由目标板实现，主机编译时使用默认空实现。
 */

#ifndef LIN_H
#define LIN_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief LIN 通道数量。 */
#define LIN_NUM_CHANNELS        ((uint8)BSW_CFG_LIN_MAX_CHANNEL)
/** @brief 单帧最大数据长度（字节）。 */
#define LIN_MAX_DATA_LENGTH     ((uint8)8U)
/** @brief 每通道发送队列深度。 */
#define LIN_TX_QUEUE_SIZE       ((uint8)8U)
/** @brief LIN 帧 ID 上限（6 位标识符）。 */
#define LIN_MAX_FRAME_ID        ((uint8)0x3FU)
/** @brief LinIf PDU 0 对应的 LIN 帧 ID。 */
#define LIN_FRAME_ID_BASE       ((uint8)0x10U)
/** @brief PDU 数量（帧 ID 0x10..0x17）。 */
#define LIN_NUM_PDUS            ((uint8)8U)

/**
 * @brief  初始化 LIN 驱动。
 *
 * 清空所有通道发送队列；重复调用是允许的。
 */
void Lin_Init(void);

/**
 * @brief  反初始化 LIN 驱动。
 *
 * 丢弃队列中未发送的帧。
 */
void Lin_DeInit(void);

/**
 * @brief  周期主函数。
 *
 * 每个通道每周期最多发送一帧；发送成功后对帧 ID 0x10..0x17
 * 回调 LinIf_TxConfirmation，失败按重试上限丢弃并上报 Det。
 */
void Lin_MainFunction(void);

/**
 * @brief  把一帧放入指定通道的发送队列。
 * @param  channel 通道号，0..LIN_NUM_CHANNELS-1。
 * @param  id      帧 ID，0..LIN_MAX_FRAME_ID。
 * @param  data    数据区，长度 1..8。
 * @param  length  数据长度（字节）。
 * @return E_OK 表示已入队；队列满或参数越界返回 E_NOT_OK。
 */
Std_ReturnType Lin_SendFrame(uint8 channel, uint8 id, const uint8 *data,
                             uint8 length);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void Lin_GetVersionInfo(Std_VersionInfoType *versioninfo);

/**
 * @brief  硬件抽象：把一帧放到 LIN 总线上（目标板实现）。
 * @param  channel 通道号。
 * @param  id      帧 ID。
 * @param  data    数据区。
 * @param  length  数据长度（字节）。
 * @return E_OK 表示已交给硬件。
 */
Std_ReturnType Lin_Hal_Send(uint8 channel, uint8 id, const uint8 *data,
                            uint8 length);

#ifdef __cplusplus
}
#endif

#endif /* LIN_H */
