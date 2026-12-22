/**
 * @file    WdgM.h
 * @brief   SmartCarOs Watchdog Manager: Alive/Deadline/Logical supervisors,
 *          checkpoint API and configurable fault actions.
 */

#ifndef WDGM_H
#define WDGM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint16 WdgM_SupervisedEntityIdType;

typedef uint8 WdgM_LocalStatusType;
#define WDGM_LOCAL_STATUS_OK            ((WdgM_LocalStatusType)0U)
#define WDGM_LOCAL_STATUS_FAILED        ((WdgM_LocalStatusType)1U)
#define WDGM_LOCAL_STATUS_EXPIRED       ((WdgM_LocalStatusType)2U)
#define WDGM_LOCAL_STATUS_DEACTIVATED   ((WdgM_LocalStatusType)3U)

typedef uint8 WdgM_ModeType;
#define WDGM_MODE_OFF       ((WdgM_ModeType)0U)
#define WDGM_MODE_SLOW      ((WdgM_ModeType)1U)
#define WDGM_MODE_FAST      ((WdgM_ModeType)2U)

typedef enum WdgM_SupervisorType_tag {
    WDGM_SUPERVISOR_ALIVE = 0,
    WDGM_SUPERVISOR_DEADLINE,
    WDGM_SUPERVISOR_LOGICAL
} WdgM_SupervisorType;

typedef struct WdgM_SupervisorConfigType_tag {
    WdgM_SupervisorType type;
    uint32              timeoutMs;
    uint8               wdgIndex;
    void              (*pFaultAction)(void);
} WdgM_SupervisorConfigType;

#define WDGM_MAX_SUPERVISOR_NUM     ((uint8)4U)
#define WDGM_NUM_ENTITIES           ((uint16)WDGM_MAX_SUPERVISOR_NUM)
#define WDGM_MAIN_PERIOD_MS         ((uint32)10U)

/** @brief Weak supervisor configuration table. */
extern const WdgM_SupervisorConfigType
    WdgM_ConfigTable[WDGM_MAX_SUPERVISOR_NUM];

void WdgM_Init(void);
void WdgM_MainFunction(void);
void WdgM_Alive(uint8 SupervisorId);
void WdgM_StartDeadline(uint8 SupervisorId);
void WdgM_StopDeadline(uint8 SupervisorId);
void WdgM_LogicalCheck(uint8 SupervisorId, boolean Condition);

Std_ReturnType WdgM_CheckpointReached(WdgM_SupervisedEntityIdType seId,
                                     uint8 checkpointId);
Std_ReturnType WdgM_SetMode(WdgM_ModeType mode);
Std_ReturnType WdgM_GetMode(WdgM_ModeType *mode);
Std_ReturnType WdgM_GetLocalStatus(WdgM_SupervisedEntityIdType seId,
                                   WdgM_LocalStatusType *status);
Std_ReturnType WdgM_PerformReset(void);
void WdgM_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL: feed hardware watchdog. */
void WdgM_Hal_TriggerWatchdog(void);
/** @brief HAL: monotonic millisecond counter (target board override). */
uint32 WdgM_Hal_GetTimeMs(void);

#ifdef __cplusplus
}
#endif

#endif /* WDGM_H */
