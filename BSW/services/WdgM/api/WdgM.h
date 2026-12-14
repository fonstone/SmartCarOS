/**
 * @file    WdgM.h
 * @brief   SmartCarOs 看门狗管理（Watchdog Manager）。
 *
 * 每实体支持 Alive 计数监督与 Deadline 超时监督；超限进入 FAILED，
 * 超过容忍次数后触发 EXPIRED 并执行复位。
 */

#ifndef WDGM_H
#define WDGM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 受监督实体 ID。 */
typedef uint16 WdgM_SupervisedEntityIdType;

/** @brief 本地状态。 */
typedef uint8 WdgM_LocalStatusType;
#define WDGM_LOCAL_STATUS_OK            ((WdgM_LocalStatusType)0U)
#define WDGM_LOCAL_STATUS_FAILED        ((WdgM_LocalStatusType)1U)
#define WDGM_LOCAL_STATUS_EXPIRED       ((WdgM_LocalStatusType)2U)
#define WDGM_LOCAL_STATUS_DEACTIVATED   ((WdgM_LocalStatusType)3U)

/** @brief 模式。 */
typedef uint8 WdgM_ModeType;
#define WDGM_MODE_OFF       ((WdgM_ModeType)0U)
#define WDGM_MODE_SLOW      ((WdgM_ModeType)1U)
#define WDGM_MODE_FAST      ((WdgM_ModeType)2U)

/** @brief 初始化。 */
void WdgM_Init(void);
/** @brief 周期主函数。 */
void WdgM_MainFunction(void);
/** @brief 上报检查点。 */
Std_ReturnType WdgM_CheckpointReached(WdgM_SupervisedEntityIdType seId,
                                     uint8 checkpointId);
/** @brief 设置模式。 */
Std_ReturnType WdgM_SetMode(WdgM_ModeType mode);
/** @brief 读取模式。 */
Std_ReturnType WdgM_GetMode(WdgM_ModeType *mode);
/** @brief 读取实体本地状态。 */
Std_ReturnType WdgM_GetLocalStatus(WdgM_SupervisedEntityIdType seId,
                                   WdgM_LocalStatusType *status);
/** @brief 执行复位。 */
Std_ReturnType WdgM_PerformReset(void);
/** @brief 读取版本信息。 */
void WdgM_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：喂狗（目标板实现）。 */
void WdgM_Hal_TriggerWatchdog(void);

#ifdef __cplusplus
}
#endif

#endif /* WDGM_H */
