/**
 * @file    ComM.h
 * @brief   SmartCarOs 通信管理（Communication Manager）。
 *
 * 负责通信模式仲裁（NO/SILENT/FULL）、总线状态机驱动与 PNC 管理。
 */

#ifndef COMM_H
#define COMM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 用户/通道号（本工程一个通道对应一个用户）。 */
typedef uint8 ComM_UserHandleType;
/** @brief 通信模式。 */
typedef uint8 ComM_ModeType;
#define COMM_NO_COMMUNICATION       ((ComM_ModeType)0U)
#define COMM_SILENT_COMMUNICATION   ((ComM_ModeType)1U)
#define COMM_FULL_COMMUNICATION     ((ComM_ModeType)2U)

/** @brief 抑制状态位。 */
typedef uint8 ComM_InhibitionStatusType;
#define COMM_INHIBITION_NONE        ((ComM_InhibitionStatusType)0x00U)
#define COMM_INHIBITION_REQUEST     ((ComM_InhibitionStatusType)0x01U)

#define COMM_NUM_CHANNELS           ((uint8)4U)
#define COMM_NUM_PNCS               ((uint8)8U)

/** @brief 初始化。 */
void ComM_Init(void);
/** @brief 反初始化。 */
void ComM_DeInit(void);
/** @brief 周期主函数：仲裁并驱动总线状态机。 */
void ComM_MainFunction(void);

/** @brief 请求通信模式。 */
Std_ReturnType ComM_RequestComMode(ComM_UserHandleType user, ComM_ModeType mode);
/** @brief 读取请求模式。 */
Std_ReturnType ComM_GetRequestedMode(ComM_UserHandleType user,
                                     ComM_ModeType *mode);
/** @brief 读取当前模式。 */
Std_ReturnType ComM_GetCurrentMode(ComM_UserHandleType user,
                                   ComM_ModeType *mode);
/** @brief 读取最大允许模式。 */
Std_ReturnType ComM_GetMaxComMode(ComM_UserHandleType user,
                                  ComM_ModeType *mode);
/** @brief 读取抑制状态。 */
Std_ReturnType ComM_GetInhibitionStatus(ComM_UserHandleType user,
                                        ComM_InhibitionStatusType *status);

/** @brief 请求/释放 PNC。 */
Std_ReturnType ComM_RequestPNC(uint8 pncId);
Std_ReturnType ComM_ReleasePNC(uint8 pncId);
boolean ComM_GetPNCStatus(uint8 pncId);

/* 总线状态机回调。 */
void ComM_BusSM_ModeIndication(uint8 channel, ComM_ModeType mode);
void ComM_Nm_NetworkMode(uint8 channel);
void ComM_Nm_BusSleepMode(uint8 channel);
void ComM_Nm_PrepareBusSleepMode(uint8 channel);

/** @brief 读取版本信息。 */
void ComM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* COMM_H */
