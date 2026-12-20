/**
 * @file    CanNm.h
 * @brief   SmartCarOs CAN 网络管理（CAN Network Management）。
 *
 * 标准 NM PDU：byte0 控制字节、byte1 节点 ID、byte2..3 用户数据、byte4..7 PN 向量；
 * 支持重复报文阶段、超时休眠、节点 ReadySleep 监控、被动唤醒与 ComM 通知。
 */

#ifndef CANNM_H
#define CANNM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 网络状态（保留既有数值，增加 READY_BUS_SLEEP=4）。 */
typedef uint8 CanNm_StateType;
#define CANNM_STATE_BUS_SLEEP           ((CanNm_StateType)0U)
#define CANNM_STATE_PREPARE_BUS_SLEEP   ((CanNm_StateType)1U)
#define CANNM_STATE_READY_SLEEP         ((CanNm_StateType)2U)
#define CANNM_STATE_NORMAL              ((CanNm_StateType)3U)
#define CANNM_STATE_READY_BUS_SLEEP     ((CanNm_StateType)4U)

#define CANNM_NUM_CHANNELS      ((uint8)BSW_CFG_CANNM_MAX_CHANNEL)
#define CANNM_PDU_LENGTH        ((uint8)8U)
#define CANNM_USER_DATA_LENGTH  ((uint8)2U)
#define CANNM_PN_OFFSET         ((uint8)4U)
#define CANNM_PN_VECTOR_LENGTH  ((uint8)4U)
#define CANNM_MAX_NODES         ((uint8)8U)

/** @brief 控制字节位。 */
#define CANNM_CTRL_REPEAT_MSG_REQ   ((uint8)0x01U)
#define CANNM_CTRL_NM_DATA_BIT      ((uint8)0x02U)
#define CANNM_CTRL_READY_SLEEP_BIT  ((uint8)0x04U)
#define CANNM_CTRL_WAKEUP_BIT       ((uint8)0x08U)

/** @brief 统计。 */
typedef struct CanNm_StatisticsType_tag {
    uint32 TxFrames;
    uint32 RxFrames;
    uint32 Wakeups;
    uint32 Sleeps;
    uint32 MessageTimeouts;
    uint32 TxConfirmations;
} CanNm_StatisticsType;

/** @brief 初始化。 */
void CanNm_Init(void);
/** @brief 周期主函数。 */
void CanNm_MainFunction(void);
/** @brief 网络请求。 */
Std_ReturnType CanNm_NetworkRequest(uint8 channel);
/** @brief 网络释放。 */
Std_ReturnType CanNm_NetworkRelease(uint8 channel);
/** @brief 被动唤醒。 */
Std_ReturnType CanNm_PassiveStartUp(uint8 channel);
/** @brief 读取状态。 */
uint8 CanNm_GetState(uint8 channel);
/** @brief 设置/读取节点 ID。 */
Std_ReturnType CanNm_SetNodeId(uint8 channel, uint8 NodeId);
uint8 CanNm_GetNodeId(uint8 channel);
/** @brief 读取 NM PDU 数据。 */
Std_ReturnType CanNm_GetPduData(uint8 channel, uint8 *data, uint8 *length);
/** @brief 写入用户数据。 */
Std_ReturnType CanNm_SetUserData(uint8 channel, const uint8 *data, uint8 length);
/** @brief 接收指示。 */
void CanNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 发送确认。 */
void CanNm_TxConfirmation(PduIdType TxPduId);
/** @brief 读取 PN 位向量。 */
uint32 CanNm_GetPncVector(uint8 channel);
/** @brief 设置 PN 过滤掩码。 */
Std_ReturnType CanNm_SetPncFilterMask(uint8 channel, uint32 mask);
/** @brief 查询节点在线状态。 */
boolean CanNm_IsNodeOnline(uint8 channel, uint8 NodeId);
/** @brief 设置通道映射（ComM 通道、PduR 与 CanIf 发送 PDU）。 */
Std_ReturnType CanNm_SetChannelMapping(uint8 channel, uint8 comChannel,
                                       PduIdType pduRId, PduIdType canIfId);
/** @brief 读取通道映射（无效通道返回 E_NOT_OK）。 */
Std_ReturnType CanNm_GetChannelMapping(uint8 channel, uint8 *comChannel,
                                       PduIdType *pduRId, PduIdType *canIfId,
                                       boolean *valid);
/** @brief 读取统计。 */
Std_ReturnType CanNm_GetStatistics(CanNm_StatisticsType *stats);
/** @brief 读取版本信息。 */
void CanNm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief 目标板 HAL：发送 NM PDU（弱符号，默认成功）。 */
Std_ReturnType CanNm_Hal_Transmit(uint8 channel, const uint8 *data,
                                  uint16 length);

#ifdef __cplusplus
}
#endif

#endif /* CANNM_H */
