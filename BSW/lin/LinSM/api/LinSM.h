/**
 * @file    LinSM.h
 * @brief   SmartCarOs LIN 状态管理（LIN State Manager）。
 *
 * 本工程只有一条 LIN 物理总线（LIN 通道 0，对应 ComM 通道 2）；
 * 逻辑网络 0..LINSM_NUM_NETWORKS-1 共享该总线，模式按最大请求仲裁。
 */

#ifndef LINSM_H
#define LINSM_H

#include "Std_Types.h"
#include "ComM.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief LinSM 逻辑网络数量。 */
#define LINSM_NUM_NETWORKS      ((uint8)BSW_CFG_LIN_MAX_CHANNEL)
/** @brief 物理 LIN 通道号。 */
#define LINSM_LIN_CHANNEL       ((uint8)0U)
/** @brief LIN 总线对应的 ComM 通道号。 */
#define LINSM_COMM_CHANNEL      ((uint8)2U)
/** @brief 启动阶段占用的主函数周期数。 */
#define LINSM_STARTUP_CYCLES    ((uint8)2U)

/** @brief 网络状态。 */
typedef uint8 LinSM_StateType;
#define LINSM_STATE_NO_COMMUNICATION        ((LinSM_StateType)0U)
#define LINSM_STATE_STARTUP                 ((LinSM_StateType)1U)
#define LINSM_STATE_FULL_COMMUNICATION      ((LinSM_StateType)2U)
#define LINSM_STATE_SILENT_COMMUNICATION    ((LinSM_StateType)3U)

/**
 * @brief  初始化 LinSM。
 */
void LinSM_Init(void);

/**
 * @brief  周期主函数：推进状态机并向 ComM 上报模式。
 *
 * 每个周期都会调用 ComM_BusSM_ModeIndication。
 */
void LinSM_MainFunction(void);

/**
 * @brief  请求网络通信模式。
 * @param  network 逻辑网络号，0..LINSM_NUM_NETWORKS-1。
 * @param  mode    COMM_NO_COMMUNICATION / COMM_SILENT_COMMUNICATION /
 *                 COMM_FULL_COMMUNICATION。
 * @return E_OK 表示请求已记录。
 */
Std_ReturnType LinSM_RequestComMode(uint8 network, ComM_ModeType mode);

/**
 * @brief  读取当前通信模式。
 * @param  network 逻辑网络号。
 * @param  mode    输出当前模式，不可为 NULL_PTR。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType LinSM_GetCurrentComMode(uint8 network, ComM_ModeType *mode);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void LinSM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* LINSM_H */
