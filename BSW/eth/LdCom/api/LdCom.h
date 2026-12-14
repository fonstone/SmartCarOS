/**
 * @file    LdCom.h
 * @brief   SmartCarOs 大数据 COM（Large Data Communication）。
 *
 * 对超过单帧容量的 I-PDU 做分片/重组：每片 2 字节片头
 * （高 4 位序号 + bit0 后续标志）+ 最多 124 字节载荷，
 * 重组缓冲 256 字节。
 */

#ifndef LDCOM_H
#define LDCOM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 本层 PDU 数量。 */
#define LDCOM_NUM_PDU                   ((PduIdType)4U)
/** @brief 分片发送使用的 SoAd PDU 起始号。 */
#define LDCOM_SOAD_PDU_BASE             ((PduIdType)4U)
/** @brief 重组缓冲大小。 */
#define LDCOM_BUFFER_SIZE               ((uint16)256U)
/** @brief 片头长度。 */
#define LDCOM_FRAGMENT_HEADER_SIZE      ((uint16)2U)
/** @brief 单片最大载荷（256 字节消息最多 3 片，适配 4 深度套接字队列）。 */
#define LDCOM_MAX_FRAGMENT_PAYLOAD      ((uint16)124U)
/** @brief 单帧最大长度。 */
#define LDCOM_FRAME_SIZE                ((uint16)(LDCOM_FRAGMENT_HEADER_SIZE + LDCOM_MAX_FRAGMENT_PAYLOAD))

/**
 * @brief  初始化 LdCom（同时初始化 SoAd/TcpIp）。
 */
void LdCom_Init(void);

/**
 * @brief  分片发送一个大 PDU。
 * @param  TxPduId     PDU 号（0..LDCOM_NUM_PDU-1）。
 * @param  PduInfoPtr  完整报文。
 * @return E_OK 表示所有分片均已交给 SoAd。
 */
Std_ReturnType LdCom_Transmit(PduIdType TxPduId,
                              const PduInfoType *PduInfoPtr);

/**
 * @brief  接收一个分片，收齐后交 Com。
 * @param  RxPduId     PDU 号。
 * @param  PduInfoPtr  分片数据。
 */
void LdCom_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void LdCom_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* LDCOM_H */
