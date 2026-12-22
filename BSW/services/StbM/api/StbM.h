/**
 * @file    StbM.h
 * @brief   SmartCarOs Synchronized Time-base Manager.
 */

#ifndef STBM_H
#define STBM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Time-base identifier. */
typedef uint8 StbM_TimeBaseIdType;

/** @brief Time-base synchronization status bits. */
typedef uint8 StbM_TimeBaseStatusType;
#define STBM_STATUS_OK                  ((StbM_TimeBaseStatusType)0x00U)
#define STBM_STATUS_SYNC_TO_GATEWAY     ((StbM_TimeBaseStatusType)0x01U)
#define STBM_STATUS_SYNC_TO_LOCAL       ((StbM_TimeBaseStatusType)0x02U)
#define STBM_STATUS_TIMEOUT             ((StbM_TimeBaseStatusType)0x04U)
#define STBM_STATUS_GLOBAL_TIME_BASE    ((StbM_TimeBaseStatusType)0x08U)
#define STBM_STATUS_RATE_CORRECTION     ((StbM_TimeBaseStatusType)0x10U)

#define STBM_TIME_SYNCED                STBM_STATUS_SYNC_TO_GATEWAY
#define STBM_TIME_LOCAL                 STBM_STATUS_SYNC_TO_LOCAL

/** @brief Time-base state machine. */
typedef enum StbM_TimeBaseStateType_tag {
    STBM_TIMEBASE_UNINIT = 0,
    STBM_TIMEBASE_SYNCHRONIZING,
    STBM_TIMEBASE_SYNCHRONIZED,
    STBM_TIMEBASE_UNSYNCHRONIZED
} StbM_TimeBaseStateType;

/** @brief Time stamp with status (seconds + nanoseconds). */
typedef struct StbM_TimeType_tag {
    uint32 seconds;
    uint32 nanoseconds;
    StbM_TimeBaseStatusType status;
} StbM_TimeType;

/** @brief Backward compatible timestamp alias. */
typedef StbM_TimeType StbM_TimeStampType;

/** @brief Legacy time-base view. */
typedef struct StbM_TimeBaseType_tag {
    StbM_TimeStampType      time;
    StbM_TimeBaseStatusType status;
    sint16                  rateDeviation;
} StbM_TimeBaseType;

void StbM_Init(void);
void StbM_MainFunction(void);

/** @brief Specification global time API. */
Std_ReturnType StbM_GetTime(uint8 TimeBaseId, StbM_TimeType *pTime);
/** @brief Legacy current-time API. */
Std_ReturnType StbM_GetCurrentTime(StbM_TimeBaseIdType timeBaseId,
                                   StbM_TimeStampType *time,
                                   StbM_TimeBaseStatusType *status);
Std_ReturnType StbM_SetGlobalTime(StbM_TimeBaseIdType timeBaseId,
                                  const StbM_TimeStampType *time);
Std_ReturnType StbM_UpdateTime(StbM_TimeBaseIdType timeBaseId,
                               const StbM_TimeStampType *time);
Std_ReturnType StbM_SetOffset(StbM_TimeBaseIdType timeBaseId,
                              const StbM_TimeStampType *offset);
Std_ReturnType StbM_GetRateDeviation(StbM_TimeBaseIdType timeBaseId,
                                     sint16 *rateDeviation);
Std_ReturnType StbM_SetRateDeviation(StbM_TimeBaseIdType timeBaseId,
                                     sint16 rateDeviation);
StbM_TimeBaseStateType StbM_GetTimeBaseState(uint8 TimeBaseId);

void StbM_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL: elapsed nanoseconds since last call. */
uint32 StbM_Hal_GetElapsedNanoseconds(void);

#ifdef __cplusplus
}
#endif

#endif /* STBM_H */
