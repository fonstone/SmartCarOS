/**
 * @file    UdpNm.h
 * @brief   SmartCarOs UDP 网络管理（基于 IP 的 NM，含 PNC 与 SOME/IP-SD 联动）。
 */

#ifndef UDPNM_H
#define UDPNM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 网络状态（保留既有数值，增加 READY_BUS_SLEEP=4）。 */
typedef uint8 UdpNm_StateType;
#define UDPNM_STATE_BUS_SLEEP           ((UdpNm_StateType)0U)
#define UDPNM_STATE_PREPARE_BUS_SLEEP   ((UdpNm_StateType)1U)
#define UDPNM_STATE_READY_SLEEP         ((UdpNm_StateType)2U)
#define UDPNM_STATE_NORMAL              ((UdpNm_StateType)3U)
#define UDPNM_STATE_READY_BUS_SLEEP     ((UdpNm_StateType)4U)

#define UDPNM_NUM_CHANNELS      ((uint8)2U)
#define UDPNM_COMM_CHANNEL      ((uint8)3U)
#define UDPNM_PDU_LENGTH        ((uint8)10U)
#define UDPNM_USER_DATA_LENGTH  ((uint8)4U)
#define UDPNM_PN_OFFSET         ((uint8)6U)
#define UDPNM_PN_VECTOR_LENGTH  ((uint8)4U)
#define UDPNM_CTRL_REPEAT_MSG_REQ   ((uint8)0x01U)
#define UDPNM_CTRL_NM_DATA_BIT      ((uint8)0x02U)
#define UDPNM_CTRL_READY_SLEEP_BIT  ((uint8)0x04U)
#define UDPNM_CTRL_WAKEUP_BIT       ((uint8)0x08U)

/** @brief 统计。 */
typedef struct UdpNm_StatisticsType_tag {
    uint32 TxFrames;
    uint32 RxFrames;
    uint32 Wakeups;
    uint32 Sleeps;
    uint32 MessageTimeouts;
} UdpNm_StatisticsType;

void UdpNm_Init(void);
void UdpNm_MainFunction(void);

Std_ReturnType UdpNm_NetworkRequest(uint8 channel);
Std_ReturnType UdpNm_NetworkRelease(uint8 channel);
Std_ReturnType UdpNm_PassiveStartUp(uint8 channel);
uint8 UdpNm_GetState(uint8 channel);
Std_ReturnType UdpNm_SetNodeId(uint8 channel, uint8 NodeId);
uint8 UdpNm_GetNodeId(uint8 channel);
Std_ReturnType UdpNm_GetPduData(uint8 channel, uint8 *data, uint8 *length);
Std_ReturnType UdpNm_SetUserData(uint8 channel, const uint8 *data, uint8 length);
void UdpNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void UdpNm_TxConfirmation(PduIdType TxPduId);
uint32 UdpNm_GetPncVector(uint8 channel);
Std_ReturnType UdpNm_SetPncFilterMask(uint8 channel, uint32 mask);
/** @brief 配置 PNC 位掩码与 SOME/IP-SD 服务联动；mask=0 表示取消。 */
Std_ReturnType UdpNm_SetPncSdMapping(uint8 channel, uint32 pncMask,
                                     uint16 serviceId, uint16 instanceId);
Std_ReturnType UdpNm_GetStatistics(UdpNm_StatisticsType *stats);
void UdpNm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/* 目标板 HAL：发送 NM 报文（弱符号）。 */
Std_ReturnType UdpNm_Hal_Transmit(uint8 channel, const uint8 *data, uint8 length);

#ifdef __cplusplus
}
#endif

#endif /* UDPNM_H */
