/**
 * @file    LinTp.h
 * @brief   SmartCarOs LIN 传输层（简化 ISO 15765 风格分段）。
 *
 * 单帧承载 1..6 字节；超过 6 字节使用首帧 + 连续帧（每帧 7 字节）。
 * 帧通过 LinIf_Transmit 发出，LIN TP 使用 LinIf PDU 0..3（帧 ID 0x10..0x13）。
 */

#ifndef LINTP_H
#define LINTP_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief LIN TP 通道数量。 */
#define LINTP_NUM_CHANNELS      ((uint8)BSW_CFG_LIN_MAX_CHANNEL)
/** @brief 单个 SDU 的最大长度（字节）。 */
#define LINTP_MAX_SDU           ((uint16)64U)
/** @brief 单帧可承载的数据长度。 */
#define LINTP_SF_MAX_DATA       ((uint8)6U)
/** @brief 连续帧可承载的数据长度。 */
#define LINTP_CF_DATA           ((uint8)7U)
/** @brief LIN TP 使用的 LinIf PDU 基址。 */
#define LINTP_LINIF_PDU_BASE    ((PduIdType)0U)

/** @brief PCI：单帧。 */
#define LINTP_PCI_SF            ((uint8)0x00U)
/** @brief PCI：首帧。 */
#define LINTP_PCI_FF            ((uint8)0x10U)
/** @brief PCI：连续帧。 */
#define LINTP_PCI_CF            ((uint8)0x20U)

/**
 * @brief  初始化 LinTp。
 */
void LinTp_Init(void);

/**
 * @brief  周期主函数：发送连续帧并推进接收超时。
 */
void LinTp_MainFunction(void);

/**
 * @brief  发送一个 SDU。
 * @param  TxPduId    上层 PDU 号，通道 = TxPduId % LINTP_NUM_CHANNELS。
 * @param  PduInfoPtr SDU 数据，长度 1..LINTP_MAX_SDU。
 * @return E_OK 表示已开始发送。
 */
Std_ReturnType LinTp_Transmit(PduIdType TxPduId,
                              const PduInfoType *PduInfoPtr);

/**
 * @brief  接收指示：解析单帧/首帧/连续帧。
 * @param  RxPduId    接收 PDU 号。
 * @param  PduInfoPtr 收到的 LIN 帧。
 */
void LinTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  发送确认。
 * @param  TxPduId 已完成发送的 PDU 号。
 * @param  result  E_OK 表示成功，其余值终止当前传输。
 */
void LinTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);

/**
 * @brief  读取已重组完成的接收 SDU（读取后清空）。
 * @param  channel 通道号，0..LINTP_NUM_CHANNELS-1。
 * @param  data    输出缓冲，至少 LINTP_MAX_SDU 字节。
 * @param  length  输出实际长度，不可为 NULL_PTR。
 * @return E_OK 表示有完整 SDU 可取。
 */
Std_ReturnType LinTp_GetRxData(uint8 channel, uint8 *data, uint16 *length);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void LinTp_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* LINTP_H */
