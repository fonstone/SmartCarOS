/**
 * @file    Nm.h
 * @brief   SmartCarOs 通用网络管理协调器（Generic Network Management）。
 *
 * 统一五态状态机（BUS_SLEEP/PREPARE_BUS_SLEEP/READY_BUS_SLEEP/NORMAL/
 * READY_SLEEP）、重复报文阶段、超时机制、节点在线监控与 PN 位向量。
 */

#ifndef NM_H
#define NM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 通用 Nm 通道数量（与 ComM 通道数一致）。 */
#define NM_NUM_CHANNELS             ((uint8)4U)
/** @brief 通用 Nm 最大通道配置数量。 */
#define NM_MAX_CHANNEL_NUM          NM_NUM_CHANNELS
/** @brief NM PDU 最大长度。 */
#define NM_MAX_PDU_LEN              ((uint8)12U)
/** @brief 标准 NM PDU 长度：控制 + 节点ID + 4 字节用户数据 + 4 字节 PN。 */
#define NM_PDU_LENGTH               ((uint8)10U)
#define NM_USER_DATA_LENGTH         ((uint8)4U)
#define NM_PN_OFFSET                ((uint8)6U)
#define NM_PN_VECTOR_LENGTH         ((uint8)4U)
/** @brief 每通道监控的最大节点数。 */
#define NM_MAX_NODES                ((uint8)8U)

/** @brief 网络管理状态（保留既有数值，增加 READY_BUS_SLEEP=4）。 */
typedef uint8 Nm_StateType;
#define NM_STATE_BUS_SLEEP           ((Nm_StateType)0U)
#define NM_STATE_PREPARE_BUS_SLEEP   ((Nm_StateType)1U)
#define NM_STATE_READY_SLEEP         ((Nm_StateType)2U)
#define NM_STATE_NORMAL              ((Nm_StateType)3U)
#define NM_STATE_READY_BUS_SLEEP     ((Nm_StateType)4U)

/** @brief 通道静态配置。 */
typedef struct Nm_ChannelConfigType_tag {
    uint8      channelId;
    uint8      nodeId;
    uint32     cycleTimeMs;
    uint32     repeatTimeMs;
    uint8      repeatMessageNum;
    uint32     messageTimeoutMs;
    uint32     readySleepTimeMs;
    uint32     wakeupTimeoutMs;
    boolean    fastSleepEnable;
    boolean    pnSupport;
    uint8      pnVectorLen;
    PduIdType  txPduId;
    PduIdType  rxPduId;
} Nm_ChannelConfigType;

/** @brief 节点在线状态。 */
typedef struct Nm_NodeType_tag {
    uint8   nodeId;
    boolean used;
    boolean online;
    boolean readySleep;
    uint32  timer;
} Nm_NodeType;

/** @brief 通道控制块。 */
typedef struct Nm_ChannelCtrlType_tag {
    Nm_StateType state;
    boolean      networkRequest;
    boolean      passiveWakeup;
    boolean      nmPduReceived;
    boolean      allNodesReady;
    boolean      wakeUpBit;
    uint32       cycleTimer;
    uint32       repeatTimer;
    uint32       messageTimeoutTimer;
    uint32       readySleepTimer;
    uint8        repeatCounter;
    uint8        nodeId;
    uint32       pncVector;
    uint32       pncFilter;
    uint8        userData[NM_USER_DATA_LENGTH];
    uint8        txPduBuf[NM_MAX_PDU_LEN];
    uint8        rxPduBuf[NM_MAX_PDU_LEN];
    Nm_NodeType  nodes[NM_MAX_NODES];
} Nm_ChannelCtrlType;

/** @brief 统计。 */
typedef struct Nm_StatisticsType_tag {
    uint32 TxFrames;
    uint32 RxFrames;
    uint32 Wakeups;
    uint32 Sleeps;
    uint32 MessageTimeouts;
    uint32 StateChanges;
    uint32 PncRxCount;
} Nm_StatisticsType;

/** @brief 初始化通用 Nm。 */
void Nm_Init(void);
/** @brief 周期主函数：推进全部通道状态机。 */
void Nm_MainFunction(void);
/** @brief 推进单个通道状态机。 */
void Nm_MainFunctionChannel(uint8 ChannelIdx);
/** @brief 请求网络。 */
Std_ReturnType Nm_NetworkRequest(uint8 ChannelIdx);
/** @brief 释放网络。 */
Std_ReturnType Nm_NetworkRelease(uint8 ChannelIdx);
/** @brief 被动唤醒（总线中断/接收唤醒帧触发）。 */
Std_ReturnType Nm_PassiveStartUp(uint8 ChannelIdx);
/** @brief 读取 NM 状态。 */
uint8 Nm_GetState(uint8 ChannelIdx);
/** @brief 设置/读取节点地址。 */
Std_ReturnType Nm_SetNodeAddress(uint8 ChannelIdx, uint8 NodeId);
uint8 Nm_GetNodeAddress(uint8 ChannelIdx);
/** @brief NM 报文接收指示。 */
void Nm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief NM 报文发送确认。 */
void Nm_TxConfirmation(PduIdType TxPduId);
/** @brief 读取发送 PDU 缓冲。 */
Std_ReturnType Nm_GetPduData(uint8 ChannelIdx, uint8 *data, uint8 *length);
/** @brief 设置用户数据（最多 4 字节）。 */
Std_ReturnType Nm_SetUserData(uint8 ChannelIdx, const uint8 *data,
                              uint8 length);
/** @brief 读取最近接收并按掩码过滤的 PN 向量。 */
uint32 Nm_GetPncVector(uint8 ChannelIdx);
/** @brief 设置 PNC 过滤掩码。 */
Std_ReturnType Nm_SetPncFilterMask(uint8 ChannelIdx, uint32 mask);
/** @brief 查询指定节点是否在线。 */
boolean Nm_IsNodeOnline(uint8 ChannelIdx, uint8 NodeId);
/** @brief 读取统计。 */
Std_ReturnType Nm_GetStatistics(Nm_StatisticsType *stats);
/** @brief 读取版本信息。 */
void Nm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief 目标板 HAL：发送 NM PDU（弱符号，默认成功）。 */
Std_ReturnType Nm_Hal_Transmit(uint8 channel, const uint8 *data, uint16 length);

#ifdef __cplusplus
}
#endif

#endif /* NM_H */
