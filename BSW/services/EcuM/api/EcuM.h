/**
 * @file    EcuM.h
 * @brief   SmartCarOs ECU 状态管理（ECU Manager）。
 *
 * 负责 PreOS/PostOS 初始化时序、RUN/POST_RUN 请求仲裁、唤醒源与关机目标。
 */

#ifndef ECUM_H
#define ECUM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief ECU 状态。 */
typedef uint8 EcuM_StateType;
#define ECUM_STATE_STARTUP     ((EcuM_StateType)0U)
#define ECUM_STATE_RUN         ((EcuM_StateType)1U)
#define ECUM_STATE_POST_RUN    ((EcuM_StateType)2U)
#define ECUM_STATE_SLEEP       ((EcuM_StateType)3U)
#define ECUM_STATE_SHUTDOWN    ((EcuM_StateType)4U)
#define ECUM_STATE_OFF         ((EcuM_StateType)5U)

/** @brief 关机目标。 */
typedef uint8 EcuM_ShutdownTargetType;
#define ECUM_SHUTDOWN_TARGET_SLEEP  ((EcuM_ShutdownTargetType)0U)
#define ECUM_SHUTDOWN_TARGET_RESET  ((EcuM_ShutdownTargetType)1U)
#define ECUM_SHUTDOWN_TARGET_OFF    ((EcuM_ShutdownTargetType)2U)

/** @brief 唤醒源位图。 */
typedef uint32 EcuM_WakeupSourceType;

#define ECUM_MAX_USERS      ((uint8)8U)

/**
 * @brief  PreOS 初始化：按依赖顺序初始化存储栈、通信栈、服务层。
 */
void EcuM_Init(void);

/**
 * @brief  PostOS 初始化：启动 Dem/Dcm 等依赖 OS 的模块。
 */
void EcuM_StartupTwo(void);

/**
 * @brief  周期主函数：RUN/POST_RUN 仲裁与关机推进。
 */
void EcuM_MainFunction(void);

/** @brief 请求 RUN 模式。 */
Std_ReturnType EcuM_RequestRUN(uint8 user);
/** @brief 释放 RUN 模式。 */
Std_ReturnType EcuM_ReleaseRUN(uint8 user);
/** @brief 请求 POST_RUN 模式。 */
Std_ReturnType EcuM_RequestPOST_RUN(uint8 user);
/** @brief 释放 POST_RUN 模式。 */
Std_ReturnType EcuM_ReleasePOST_RUN(uint8 user);

/** @brief 读取当前状态。 */
EcuM_StateType EcuM_GetState(void);

/** @brief 选择关机目标与模式。 */
Std_ReturnType EcuM_SelectShutdownTarget(EcuM_ShutdownTargetType target,
                                         uint8 mode);

/** @brief 请求关机。 */
Std_ReturnType EcuM_GoDown(uint8 caller);

/** @brief 执行关机流程。 */
void EcuM_Shutdown(void);

/** @brief 选择唤醒源。 */
Std_ReturnType EcuM_SelectWakeupSource(EcuM_WakeupSourceType source);

/** @brief 检查唤醒源是否有效。 */
Std_ReturnType EcuM_CheckWakeup(EcuM_WakeupSourceType source);

/** @brief 判断唤醒源是否被选中。 */
boolean EcuM_IsWakeupSourceValid(EcuM_WakeupSourceType source);

/** @brief 读取版本信息。 */
void EcuM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* ECUM_H */
