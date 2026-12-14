/**
 * @file    CanSM.h
 * @brief   SmartCarOs CAN 状态管理（CAN State Manager）。
 */

#ifndef CANSM_H
#define CANSM_H

#include "Std_Types.h"
#include "ComM.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CANSM_NUM_NETWORKS  ((uint8)2U)

/** @brief 网络状态。 */
typedef uint8 CanSM_StateType;
#define CANSM_STATE_NO_COMMUNICATION        ((CanSM_StateType)0U)
#define CANSM_STATE_STARTUP                 ((CanSM_StateType)1U)
#define CANSM_STATE_FULL_COMMUNICATION      ((CanSM_StateType)2U)
#define CANSM_STATE_SILENT_COMMUNICATION    ((CanSM_StateType)3U)
#define CANSM_STATE_READY_SLEEP             ((CanSM_StateType)4U)
#define CANSM_STATE_BUS_OFF                 ((CanSM_StateType)5U)

/** @brief 初始化。 */
void CanSM_Init(void);
/** @brief 周期主函数。 */
void CanSM_MainFunction(void);
/** @brief 请求通信模式。 */
Std_ReturnType CanSM_RequestComMode(uint8 network, ComM_ModeType mode);
/** @brief 读取当前通信模式。 */
Std_ReturnType CanSM_GetCurrentComMode(uint8 network, ComM_ModeType *mode);
/** @brief 总线关闭通知。 */
void CanSM_ControllerBusOff(uint8 controller);
/** @brief 发送超时通知。 */
void CanSM_TxTimeoutException(uint8 network);
/** @brief 读取版本信息。 */
void CanSM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* CANSM_H */
