/**
 * @file    SoAd.h
 * @brief   SmartCarOs 套接字适配层（Socket Adaptor）。
 *
 * 在 PDU 与 TcpIp 套接字之间做映射：发送把 PDU 写入对应套接字，
 * 主函数轮询套接字并把收到的数据以 PDU 形式上送 PduR。
 */

#ifndef SOAD_H
#define SOAD_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 本层 PDU 数量。 */
#define SOAD_NUM_PDU                ((PduIdType)8U)
/** @brief 单个 PDU 最大长度。 */
#define SOAD_MAX_PAYLOAD            ((uint16)256U)
/** @brief 主函数每周期为每个套接字最多取出的报文数。 */
#define SOAD_RX_BURST               ((uint8)4U)

/**
 * @brief  初始化套接字适配层（同时初始化 TcpIp 并打开全部套接字）。
 */
void SoAd_Init(void);

/**
 * @brief  周期主函数：从各套接字取出数据并上送 PduR。
 */
void SoAd_MainFunction(void);

/**
 * @brief  发送一个 PDU。
 * @param  TxPduId     PDU 号（0..SOAD_NUM_PDU-1）。
 * @param  PduInfoPtr  待发送数据。
 * @return E_OK 表示已交给 TcpIp。
 */
Std_ReturnType SoAd_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  接收指示：把套接字数据按 PDU 上送。
 * @param  RxPduId     PDU 号。
 * @param  PduInfoPtr  接收数据。
 */
void SoAd_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  读取 PDU 绑定的套接字号。
 * @param  pduId  PDU 号。
 * @param  sockId 输出套接字号（未打开时为 TCPIP_INVALID_SOCKET）。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType SoAd_GetSocketId(PduIdType pduId, uint16 *sockId);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void SoAd_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* SOAD_H */
