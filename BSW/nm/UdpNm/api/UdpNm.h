/**
 * @file    UdpNm.h
 * @brief   SmartCarOs UDP 网络管理（基于 IP 的 NM，含 PNC）。
 */

#ifndef UDPNM_H
#define UDPNM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 网络状态。 */
typedef uint8 UdpNm_StateType;
#define UDPNM_STATE_BUS_SLEEP           ((UdpNm_StateType)0U)
#define UDPNM_STATE_PREPARE_BUS_SLEEP   ((UdpNm_StateType)1U)
#define UDPNM_STATE_READY_SLEEP         ((UdpNm_StateType)2U)
#define UDPNM_STATE_NORMAL              ((UdpNm_StateType)3U)

#define UDPNM_NUM_CHANNELS  ((uint8)2U)

void UdpNm_Init(void);
void UdpNm_MainFunction(void);

Std_ReturnType UdpNm_NetworkRequest(uint8 channel);
Std_ReturnType UdpNm_NetworkRelease(uint8 channel);
uint8 UdpNm_GetState(uint8 channel);
Std_ReturnType UdpNm_GetPduData(uint8 channel, uint8 *data, uint8 *length);
Std_ReturnType UdpNm_SetUserData(uint8 channel, const uint8 *data, uint8 length);
void UdpNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void UdpNm_TxConfirmation(PduIdType TxPduId);
uint32 UdpNm_GetPncVector(uint8 channel);
Std_ReturnType UdpNm_SetPncFilterMask(uint8 channel, uint32 mask);
void UdpNm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/* 目标板 HAL：发送 NM 报文（弱符号）。 */
Std_ReturnType UdpNm_Hal_Transmit(uint8 channel, const uint8 *data, uint8 length);

#ifdef __cplusplus
}
#endif

#endif /* UDPNM_H */
