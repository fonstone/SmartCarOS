/**
 * @file    EthSM.h
 * @brief   SmartCarOs 以太网状态管理（Ethernet State Manager）。
 *
 * 管理以太网网络通信状态（NO/STARTUP/FULL/SILENT）与控制器物理状态
 * （OFF/PRE_SLEEP/READY/ACTIVE/LINK_DOWN），并把结果上报 ComM。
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

/** @brief 控制器状态。 */
typedef uint8 EthSM_ControllerStateType;
#define ETHSM_CTRL_UNINIT                   ((EthSM_ControllerStateType)0U)
#define ETHSM_CTRL_OFF                      ((EthSM_ControllerStateType)1U)
#define ETHSM_CTRL_PRE_SLEEP                ((EthSM_ControllerStateType)2U)
#define ETHSM_CTRL_READY                    ((EthSM_ControllerStateType)3U)
#define ETHSM_CTRL_ACTIVE                   ((EthSM_ControllerStateType)4U)
#define ETHSM_CTRL_LINK_DOWN                ((EthSM_ControllerStateType)5U)

/** @brief 初始化以太网状态管理（同时初始化 EthIf/Eth）。 */
void EthSM_Init(void);
/** @brief 周期主函数：推进状态机、链路检测、仲裁控制器模式并上报 ComM。 */
void EthSM_MainFunction(void);
/** @brief 请求网络通信模式。 */
Std_ReturnType EthSM_RequestComMode(uint8 network, ComM_ModeType mode);
/** @brief 读取当前通信模式。 */
Std_ReturnType EthSM_GetCurrentComMode(uint8 network, ComM_ModeType *mode);
/** @brief 读取网络状态。 */
Std_ReturnType EthSM_GetState(uint8 network, EthSM_StateType *state);
/** @brief 读取控制器状态。 */
Std_ReturnType EthSM_GetControllerState(uint8 controller,
                                        EthSM_ControllerStateType *state);
/** @brief 读取版本信息。 */
void EthSM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* ETHSM_H */
