/**
 * @file    EthSM.h
 * @brief   SmartCarOs 以太网状态管理（Ethernet State Manager）。
 *
 * 管理以太网网络的通信状态：NO_COMMUNICATION / STARTUP /
 * FULL_COMMUNICATION / SILENT_COMMUNICATION，并把结果上报 ComM。
 * 网络号与 ComM 通道号一致；多个网络共享控制器时按最高模式仲裁。
 */

#ifndef ETHSM_H
#define ETHSM_H

#include "Std_Types.h"
#include "ComM.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 网络数量（与 ComM 通道对齐）。 */
#define ETHSM_NUM_NETWORKS          ((uint8)4U)
/** @brief 控制器数量。 */
#define ETHSM_NUM_CONTROLLERS       ((uint8)BSW_CFG_ETH_MAX_CONTROLLER)
/** @brief ComM 分配给以太网的主通道（见 ComM_DriveBus）。 */
#define ETHSM_PRIMARY_NETWORK       ((uint8)3U)
/** @brief 启动阶段占用的主函数周期数。 */
#define ETHSM_STARTUP_CYCLES        ((uint8)2U)

/** @brief 网络状态。 */
typedef uint8 EthSM_StateType;
#define ETHSM_STATE_NO_COMMUNICATION        ((EthSM_StateType)0U)
#define ETHSM_STATE_STARTUP                 ((EthSM_StateType)1U)
#define ETHSM_STATE_FULL_COMMUNICATION      ((EthSM_StateType)2U)
#define ETHSM_STATE_SILENT_COMMUNICATION    ((EthSM_StateType)3U)

/**
 * @brief  初始化以太网状态管理（同时初始化 EthIf/Eth）。
 */
void EthSM_Init(void);

/**
 * @brief  周期主函数：推进状态机、仲裁控制器模式并上报 ComM。
 */
void EthSM_MainFunction(void);

/**
 * @brief  请求网络通信模式。
 * @param  network 网络号（0..ETHSM_NUM_NETWORKS-1）。
 * @param  mode    COMM_NO_COMMUNICATION / COMM_SILENT_COMMUNICATION /
 *                 COMM_FULL_COMMUNICATION。
 * @return E_OK 表示请求已接受。
 */
Std_ReturnType EthSM_RequestComMode(uint8 network, ComM_ModeType mode);

/**
 * @brief  读取当前通信模式。
 * @param  network 网络号。
 * @param  mode    输出模式。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType EthSM_GetCurrentComMode(uint8 network, ComM_ModeType *mode);

/**
 * @brief  读取网络状态。
 * @param  network 网络号。
 * @param  state   输出状态。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType EthSM_GetState(uint8 network, EthSM_StateType *state);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void EthSM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* ETHSM_H */
