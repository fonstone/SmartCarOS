/**
 * @file    Pnc.h
 * @brief   SmartCarOs 局部网络集群管理（Partial Network Cluster）。
 *
 * 静态 PNC 控制表：请求/释放三态状态机（INACTIVE/ACTIVE/PREPARE_SLEEP）、
 * 通道位图与 PN 位位置映射、PN 向量计算/解析以及与 ComM PNC 通道唤醒联动。
 */

#ifndef PNC_H
#define PNC_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PNC_MAX_NUM                 ((uint16)16U)
#define PNC_PN_VECTOR_BYTES         ((uint8)4U)
#define PNC_CHANNEL_NUM             ((uint8)4U)
#define PNC_PREPARE_SLEEP_CYCLES    ((uint16)50U)
#define PNC_REMOTE_TIMEOUT_CYCLES   ((uint16)50U)

/** @brief PNC 状态。 */
typedef uint8 Pnc_StateType;
#define PNC_STATE_INACTIVE          ((Pnc_StateType)0U)
#define PNC_STATE_ACTIVE            ((Pnc_StateType)1U)
#define PNC_STATE_PREPARE_SLEEP     ((Pnc_StateType)2U)

/** @brief PNC 统计。 */
typedef struct Pnc_StatisticsType_tag {
    uint32 RequestCount;
    uint32 ReleaseCount;
    uint32 Activations;
    uint32 Sleeps;
    uint32 RemoteWakeups;
    uint32 ActiveCycles;
} Pnc_StatisticsType;

/** @brief 初始化 PNC 模块（默认映射：PNC n → 通道 n%4，位位置 n）。 */
Std_ReturnType Pnc_Init(void);

/** @brief 查询 PNC 模块是否已初始化。 */
boolean Pnc_IsInitialized(void);

/** @brief 本地请求激活 PNC。 */
Std_ReturnType Pnc_Request(uint16 pncId);

/** @brief 本地释放 PNC（无远端请求时进入 PREPARE_SLEEP）。 */
Std_ReturnType Pnc_Release(uint16 pncId);

/** @brief 读取 PNC 当前状态。 */
Pnc_StateType Pnc_GetState(uint16 pncId);

/** @brief 周期主函数：推进 PNC 状态机与 ComM PNC 同步。 */
void Pnc_MainFunction(void);

/** @brief 配置 PNC 到通道位图与 PN 位位置的映射。 */
Std_ReturnType Pnc_SetChannelMapping(uint16 pncId, uint8 channelMask,
                                     uint8 bitPos);

/** @brief 读取 PNC 通道位图与位位置映射。 */
Std_ReturnType Pnc_GetMappedChannels(uint16 pncId, uint8 *channelMask,
                                     uint8 *bitPos);

/** @brief 按通道计算发送 PN 位向量（PNC 为 ACTIVE 时对应位置 1）。 */
void Pnc_CalcTxPnVector(uint8 ChannelIdx, uint8 *pPnVector);

/** @brief 按通道解析接收 PN 位向量并置位远端请求。 */
Std_ReturnType Pnc_ParseRxPnVector(uint8 ChannelIdx, const uint8 *pPnVector);

/** @brief 计算通道发送 PN 向量并转换为 Nm 模块 32 位数值表示。 */
Std_ReturnType Pnc_CalcTxPnValue(uint8 ChannelIdx, uint32 *pPnValue);

/** @brief 将 Nm 模块 32 位 PN 数值转换为 PNC 位向量并解析远端请求。 */
Std_ReturnType Pnc_ParseRxPnValue(uint8 ChannelIdx, uint32 pnValue);

/** @brief 设置 PREPARE_SLEEP 超时（主函数周期数）。 */
Std_ReturnType Pnc_SetPrepareSleepTime(uint16 cycles);

/** @brief 设置远端请求保持超时（主函数周期数）。 */
Std_ReturnType Pnc_SetRemoteTimeout(uint16 cycles);

/** @brief 读取统计。 */
Std_ReturnType Pnc_GetStatistics(Pnc_StatisticsType *stats);

/** @brief 读取版本信息。 */
void Pnc_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* PNC_H */
