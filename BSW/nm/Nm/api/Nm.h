/**
 * @file    Nm.h
 * @brief   SmartCarOs 通用网络管理协调器（Generic Network Management）。
 *
 * 通道规划：0/1 为 CAN、2 为 LIN、3 预留。通用 Nm 维护与总线 NM
 * 一致的状态机（BUS_SLEEP/PREPARE_BUS_SLEEP/READY_SLEEP/NORMAL），
 * 但不直接调用 CanNm/LinNm，避免层间耦合；总线级 NM 报文由各自
 * 模块负责。
 */

#ifndef NM_H
#define NM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 通用 Nm 通道数量（与 ComM 通道数一致）。 */
#define NM_NUM_CHANNELS     ((uint8)4U)

/** @brief 网络管理状态。 */
typedef uint8 Nm_StateType;
#define NM_STATE_BUS_SLEEP           ((Nm_StateType)0U)
#define NM_STATE_PREPARE_BUS_SLEEP   ((Nm_StateType)1U)
#define NM_STATE_READY_SLEEP         ((Nm_StateType)2U)
#define NM_STATE_NORMAL              ((Nm_StateType)3U)

/**
 * @brief  初始化通用 Nm。
 */
void Nm_Init(void);

/**
 * @brief  周期主函数：推进各通道 NM 状态机。
 */
void Nm_MainFunction(void);

/**
 * @brief  请求网络。
 * @param  channel 通道号，0..NM_NUM_CHANNELS-1。
 * @return E_OK 表示请求已记录。
 */
Std_ReturnType Nm_NetworkRequest(uint8 channel);

/**
 * @brief  释放网络。
 * @param  channel 通道号，0..NM_NUM_CHANNELS-1。
 * @return E_OK 表示释放已记录。
 */
Std_ReturnType Nm_NetworkRelease(uint8 channel);

/**
 * @brief  读取 NM 状态。
 * @param  channel 通道号。
 * @return 当前状态；通道越界返回 NM_STATE_BUS_SLEEP。
 */
uint8 Nm_GetState(uint8 channel);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void Nm_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* NM_H */
