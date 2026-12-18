/**
 * @file    LinNm.h
 * @brief   SmartCarOs LIN 网络管理（LIN Network Management）。
 *
 * 支持主/从角色：主节点按重复/周期阶段发送 NM 帧，从节点仅被动接收主节点
 * 控制字节；NM 报文通过 LinIf PDU 7（帧 ID 0x17）承载，状态变化通知 ComM。
 */

#ifndef LINNM_H
#define LINNM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief LIN NM 通道数量。 */
#define LINNM_NUM_CHANNELS      ((uint8)BSW_CFG_LIN_MAX_CHANNEL)
/** @brief LIN 总线对应的 ComM 通道号。 */
#define LINNM_COMM_CHANNEL      ((uint8)2U)
/** @brief NM 报文使用的 LinIf PDU 号。 */
#define LINNM_NM_PDU_ID         ((PduIdType)7U)
/** @brief NM 报文长度（字节）。 */
#define LINNM_NM_PDU_LENGTH     ((uint8)8U)
#define LINNM_USER_DATA_LENGTH  ((uint8)2U)
#define LINNM_PN_OFFSET         ((uint8)4U)
#define LINNM_PN_VECTOR_LENGTH  ((uint8)4U)

/** @brief 控制字节位。 */
#define LINNM_CTRL_REPEAT_MSG_REQ   ((uint8)0x01U)
#define LINNM_CTRL_NM_DATA_BIT      ((uint8)0x02U)
#define LINNM_CTRL_READY_SLEEP_BIT  ((uint8)0x04U)
#define LINNM_CTRL_WAKEUP_BIT       ((uint8)0x08U)

/** @brief 网络管理状态（保留既有数值，增加 READY_BUS_SLEEP=4）。 */
typedef uint8 LinNm_StateType;
#define LINNM_STATE_BUS_SLEEP           ((LinNm_StateType)0U)
#define LINNM_STATE_PREPARE_BUS_SLEEP   ((LinNm_StateType)1U)
#define LINNM_STATE_READY_SLEEP         ((LinNm_StateType)2U)
#define LINNM_STATE_NORMAL              ((LinNm_StateType)3U)
#define LINNM_STATE_READY_BUS_SLEEP     ((LinNm_StateType)4U)

/** @brief 主从角色。 */
typedef uint8 LinNm_RoleType;
#define LINNM_ROLE_MASTER               ((LinNm_RoleType)0U)
#define LINNM_ROLE_SLAVE                ((LinNm_RoleType)1U)

/** @brief 统计。 */
typedef struct LinNm_StatisticsType_tag {
    uint32 TxFrames;
    uint32 RxFrames;
    uint32 Wakeups;
    uint32 Sleeps;
    uint32 MessageTimeouts;
} LinNm_StatisticsType;

/** @brief 初始化 LinNm。 */
void LinNm_Init(void);
/** @brief 周期主函数。 */
void LinNm_MainFunction(void);
/** @brief 请求/释放网络。 */
Std_ReturnType LinNm_NetworkRequest(uint8 channel);
Std_ReturnType LinNm_NetworkRelease(uint8 channel);
/** @brief 被动唤醒。 */
Std_ReturnType LinNm_PassiveStartUp(uint8 channel);
/** @brief 读取状态。 */
uint8 LinNm_GetState(uint8 channel);
/** @brief 设置/读取主从角色。 */
Std_ReturnType LinNm_SetRole(uint8 channel, LinNm_RoleType role);
LinNm_RoleType LinNm_GetRole(uint8 channel);
/** @brief 设置/读取节点 ID。 */
Std_ReturnType LinNm_SetNodeId(uint8 channel, uint8 NodeId);
uint8 LinNm_GetNodeId(uint8 channel);
/** @brief 读取 PDU 数据。 */
Std_ReturnType LinNm_GetPduData(uint8 channel, uint8 *data, uint8 *length);
/** @brief 接收指示。 */
void LinNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 发送确认。 */
void LinNm_TxConfirmation(PduIdType TxPduId);
/** @brief 读取最近接收并过滤的 PN 向量。 */
uint32 LinNm_GetPncVector(uint8 channel);
/** @brief 设置 PN 过滤掩码。 */
Std_ReturnType LinNm_SetPncFilterMask(uint8 channel, uint32 mask);
/** @brief 读取统计。 */
Std_ReturnType LinNm_GetStatistics(LinNm_StatisticsType *stats);
/** @brief 读取版本信息。 */
void LinNm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief 目标板 HAL：发送 LIN NM 帧（LinIf 未初始化时的弱符号回退）。 */
Std_ReturnType LinNm_Hal_Transmit(uint8 channel, const uint8 *data,
                                  uint16 length);

#ifdef __cplusplus
}
#endif

#endif /* LINNM_H */
