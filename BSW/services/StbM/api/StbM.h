/**
 * @file    StbM.h
 * @brief   SmartCarOs 同步时基管理（Synchronized Time-base Manager）。
 */

#ifndef STBM_H
#define STBM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 时基标识。 */
typedef uint8 StbM_TimeBaseIdType;

/** @brief 时间戳（秒 + 纳秒）。 */
typedef struct StbM_TimeStampType_tag {
    uint32 seconds;
    uint32 nanoseconds;
} StbM_TimeStampType;

/** @brief 时基状态位。 */
typedef uint8 StbM_TimeBaseStatusType;
#define STBM_STATUS_OK                  ((StbM_TimeBaseStatusType)0x00U)
#define STBM_STATUS_SYNC_TO_GATEWAY     ((StbM_TimeBaseStatusType)0x01U)
#define STBM_STATUS_SYNC_TO_LOCAL       ((StbM_TimeBaseStatusType)0x02U)
#define STBM_STATUS_TIMEOUT             ((StbM_TimeBaseStatusType)0x04U)
#define STBM_STATUS_GLOBAL_TIME_BASE    ((StbM_TimeBaseStatusType)0x08U)
#define STBM_STATUS_RATE_CORRECTION     ((StbM_TimeBaseStatusType)0x10U)

/** @brief 时基状态。 */
typedef struct StbM_TimeBaseType_tag {
    StbM_TimeStampType      time;
    StbM_TimeBaseStatusType status;
    sint16                  rateDeviation;   /* ppm */
} StbM_TimeBaseType;

/** @brief 初始化。 */
void StbM_Init(void);
/** @brief 周期主函数：推进本地时基、检测同步超时。 */
void StbM_MainFunction(void);

/** @brief 读取当前时间。 */
Std_ReturnType StbM_GetCurrentTime(StbM_TimeBaseIdType timeBaseId,
                                   StbM_TimeStampType *time,
                                   StbM_TimeBaseStatusType *status);
/** @brief 设置全局时间（来自网关）。 */
Std_ReturnType StbM_SetGlobalTime(StbM_TimeBaseIdType timeBaseId,
                                  const StbM_TimeStampType *time);
/** @brief 以测量时间更新时基。 */
Std_ReturnType StbM_UpdateTime(StbM_TimeBaseIdType timeBaseId,
                               const StbM_TimeStampType *time);
/** @brief 设置偏移。 */
Std_ReturnType StbM_SetOffset(StbM_TimeBaseIdType timeBaseId,
                              const StbM_TimeStampType *offset);
/** @brief 读取速率偏差。 */
Std_ReturnType StbM_GetRateDeviation(StbM_TimeBaseIdType timeBaseId,
                                     sint16 *rateDeviation);
/** @brief 读取版本信息。 */
void StbM_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：自上次调用以来的纳秒数（目标板实现）。 */
uint32 StbM_Hal_GetElapsedNanoseconds(void);

#ifdef __cplusplus
}
#endif

#endif /* STBM_H */
