/**
 * @file    HsTp.h
 * @brief   SmartCarOs CAN FD 大 SDU 传输层（High Speed Transport Protocol）。
 *
 * 帧格式（本项目约定，单帧最长 64 字节）：
 *   - 单帧 SF：byte0 = 0x00，byte1..2 = 总长度（大端），byte3.. 为数据（≤61 字节）
 *   - 首帧 FF：byte0 = 0x10，byte1..2 = 总长度（大端），byte3..63 为前 61 字节
 *   - 连续帧 CF：byte0 = 0x20 | SN(4 位)，byte1..63 为后续 63 字节
 *
 * 物理发送通过弱符号 HsTp_Hal_Transmit 交给目标板（CAN FD 驱动）；
 * 主机编译时使用默认空实现。
 */

#ifndef HSTP_H
#define HSTP_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief HsTp 通道数量。 */
#define HSTP_NUM_CHANNELS       ((uint8)2U)
/** @brief 单个 SDU 的最大长度（字节）。 */
#define HSTP_MAX_SDU            ((uint16)512U)
/** @brief CAN FD 帧长度（字节）。 */
#define HSTP_FRAME_SIZE         ((uint16)64U)
/** @brief 单帧可承载的数据长度。 */
#define HSTP_SF_MAX_DATA        ((uint16)61U)
/** @brief 连续帧可承载的数据长度。 */
#define HSTP_CF_MAX_DATA        ((uint16)63U)
/** @brief 连续帧重传上限。 */
#define HSTP_RETRY_LIMIT        ((uint8)3U)

/** @brief PCI：单帧。 */
#define HSTP_PCI_SF             ((uint8)0x00U)
/** @brief PCI：首帧。 */
#define HSTP_PCI_FF             ((uint8)0x10U)
/** @brief PCI：连续帧。 */
#define HSTP_PCI_CF             ((uint8)0x20U)

/**
 * @brief  初始化 HsTp。
 */
void HsTp_Init(void);

/**
 * @brief  周期主函数：每周期发送一帧连续帧。
 */
void HsTp_MainFunction(void);

/**
 * @brief  发送一个 SDU。
 * @param  TxPduId    上层 PDU 号，通道 = TxPduId % HSTP_NUM_CHANNELS。
 * @param  PduInfoPtr SDU 数据，长度 1..HSTP_MAX_SDU。
 * @return E_OK 表示已开始发送。
 */
Std_ReturnType HsTp_Transmit(PduIdType TxPduId,
                             const PduInfoType *PduInfoPtr);

/**
 * @brief  接收指示：解析单帧/首帧/连续帧。
 * @param  RxPduId    接收 PDU 号。
 * @param  PduInfoPtr 收到的 CAN FD 帧。
 */
void HsTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  发送确认。
 * @param  TxPduId 已完成发送的 PDU 号。
 * @param  result  E_OK 表示成功，其余值终止当前传输。
 */
void HsTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);

/**
 * @brief  读取已重组完成的接收 SDU（读取后清空）。
 * @param  channel 通道号，0..HSTP_NUM_CHANNELS-1。
 * @param  data    输出缓冲，至少 HSTP_MAX_SDU 字节。
 * @param  length  输出实际长度，不可为 NULL_PTR。
 * @return E_OK 表示有完整 SDU 可取。
 */
Std_ReturnType HsTp_GetRxData(uint8 channel, uint8 *data, uint16 *length);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void HsTp_GetVersionInfo(Std_VersionInfoType *versioninfo);

/**
 * @brief  硬件抽象：发送一帧 CAN FD 数据（目标板实现）。
 * @param  channel 通道号。
 * @param  pduId   发送 PDU 号。
 * @param  data    帧数据。
 * @param  length  帧长度（1..64）。
 * @return E_OK 表示已交给硬件。
 */
Std_ReturnType HsTp_Hal_Transmit(uint8 channel, PduIdType pduId,
                                 const uint8 *data, uint16 length);

#ifdef __cplusplus
}
#endif

#endif /* HSTP_H */
