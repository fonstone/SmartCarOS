/**
 * @file    WdgM.c
 * @brief   WdgM implementation: Alive, Deadline and Logical supervision.
 */

#include "WdgM.h"
#include "Det.h"

#define WDGM_CHECKPOINT_MIN     ((uint8)1U)
#define WDGM_CHECKPOINT_MAX     ((uint8)32U)

typedef struct WdgM_EntityRuntimeType_tag {
    uint32 aliveTimerMs;
    uint32 deadlineStartMs;
    boolean deadlineActive;
    boolean faultLatched;
    boolean logicalCondition;
    uint8 failedCount;
    WdgM_LocalStatusType status;
} WdgM_EntityRuntimeType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static WdgM_EntityRuntimeType WdgM_Entities[WDGM_MAX_SUPERVISOR_NUM];
static WdgM_ModeType WdgM_Mode;
static boolean WdgM_Initialized;
static uint32 WdgM_HostTimeMs;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define WDGM_WEAK   __attribute__((weak))
#else
#define WDGM_WEAK
#endif

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

WDGM_WEAK const WdgM_SupervisorConfigType
    WdgM_ConfigTable[WDGM_MAX_SUPERVISOR_NUM] = {
    { WDGM_SUPERVISOR_ALIVE,    100UL, 0U, NULL_PTR },
    { WDGM_SUPERVISOR_DEADLINE, 50UL,  1U, NULL_PTR },
    { WDGM_SUPERVISOR_LOGICAL,  100UL, 2U, NULL_PTR },
    { WDGM_SUPERVISOR_ALIVE,    200UL, 3U, NULL_PTR }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

WDGM_WEAK void WdgM_Hal_TriggerWatchdog(void)
{
    /* Target board writes the watchdog service register. */
}

WDGM_WEAK uint32 WdgM_Hal_GetTimeMs(void)
{
    WdgM_HostTimeMs += WDGM_MAIN_PERIOD_MS;
    return WdgM_HostTimeMs;
}

static void WdgM_TriggerFault(uint8 SupervisorId)
{
    const WdgM_SupervisorConfigType *pCfg =
        &WdgM_ConfigTable[SupervisorId];

    WdgM_Entities[SupervisorId].faultLatched = TRUE;
    WdgM_Entities[SupervisorId].status = WDGM_LOCAL_STATUS_EXPIRED;
    if (pCfg->pFaultAction != NULL_PTR) {
        pCfg->pFaultAction();
    } else {
        (void)WdgM_PerformReset();
    }
}

void WdgM_Init(void)
{
    uint8 i;

    for (i = 0U; i < WDGM_MAX_SUPERVISOR_NUM; ++i) {
        WdgM_Entities[i].aliveTimerMs = 0U;
        WdgM_Entities[i].deadlineStartMs = 0U;
        WdgM_Entities[i].deadlineActive = FALSE;
        WdgM_Entities[i].faultLatched = FALSE;
        WdgM_Entities[i].logicalCondition = TRUE;
        WdgM_Entities[i].failedCount = 0U;
        WdgM_Entities[i].status = WDGM_LOCAL_STATUS_OK;
    }
    WdgM_Mode = WDGM_MODE_SLOW;
    WdgM_HostTimeMs = 0U;
    WdgM_Initialized = TRUE;
}

void WdgM_MainFunction(void)
{
    uint8 i;
    uint32 now;

    if (WdgM_Initialized == FALSE) {
        return;
    }
    now = WdgM_Hal_GetTimeMs();

    for (i = 0U; i < WDGM_MAX_SUPERVISOR_NUM; ++i) {
        const WdgM_SupervisorConfigType *pCfg = &WdgM_ConfigTable[i];
        WdgM_EntityRuntimeType *pEntity = &WdgM_Entities[i];

        if (pEntity->status == WDGM_LOCAL_STATUS_DEACTIVATED) {
            continue;
        }
        if (pCfg->type == WDGM_SUPERVISOR_ALIVE) {
            if (pEntity->faultLatched == FALSE) {
                pEntity->aliveTimerMs += WDGM_MAIN_PERIOD_MS;
                if (pEntity->aliveTimerMs >= pCfg->timeoutMs) {
                    WdgM_TriggerFault(i);
                }
            }
        } else if (pCfg->type == WDGM_SUPERVISOR_DEADLINE) {
            if ((pEntity->deadlineActive == TRUE) &&
                (pEntity->faultLatched == FALSE)) {
                if ((now - pEntity->deadlineStartMs) > pCfg->timeoutMs) {
                    WdgM_TriggerFault(i);
                }
            }
        } else if (pCfg->type == WDGM_SUPERVISOR_LOGICAL) {
            if ((pEntity->logicalCondition == FALSE) &&
                (pEntity->faultLatched == FALSE)) {
                WdgM_TriggerFault(i);
            }
        } else {
            /* Unknown supervisor type: keep current state. */
        }
    }

    WdgM_Hal_TriggerWatchdog();
}

void WdgM_Alive(uint8 SupervisorId)
{
    if ((SupervisorId >= WDGM_MAX_SUPERVISOR_NUM) ||
        (WdgM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return;
    }
    WdgM_Entities[SupervisorId].aliveTimerMs = 0U;
    WdgM_Entities[SupervisorId].failedCount = 0U;
    WdgM_Entities[SupervisorId].faultLatched = FALSE;
    WdgM_Entities[SupervisorId].status = WDGM_LOCAL_STATUS_OK;
}

void WdgM_StartDeadline(uint8 SupervisorId)
{
    if ((SupervisorId >= WDGM_MAX_SUPERVISOR_NUM) ||
        (WdgM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return;
    }
    WdgM_Entities[SupervisorId].deadlineStartMs = WdgM_Hal_GetTimeMs();
    WdgM_Entities[SupervisorId].deadlineActive = TRUE;
    WdgM_Entities[SupervisorId].faultLatched = FALSE;
    WdgM_Entities[SupervisorId].status = WDGM_LOCAL_STATUS_OK;
}

void WdgM_StopDeadline(uint8 SupervisorId)
{
    WdgM_EntityRuntimeType *pEntity;
    const WdgM_SupervisorConfigType *pCfg;
    uint32 now;
    uint32 elapsed;

    if ((SupervisorId >= WDGM_MAX_SUPERVISOR_NUM) ||
        (WdgM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return;
    }
    pEntity = &WdgM_Entities[SupervisorId];
    pCfg = &WdgM_ConfigTable[SupervisorId];
    if (pEntity->deadlineActive == FALSE) {
        return;
    }
    now = WdgM_Hal_GetTimeMs();
    elapsed = now - pEntity->deadlineStartMs;
    pEntity->deadlineActive = FALSE;
    if (elapsed > pCfg->timeoutMs) {
        if (pEntity->faultLatched == FALSE) {
            WdgM_TriggerFault(SupervisorId);
        }
    } else {
        pEntity->status = WDGM_LOCAL_STATUS_OK;
    }
}

void WdgM_LogicalCheck(uint8 SupervisorId, boolean Condition)
{
    if ((SupervisorId >= WDGM_MAX_SUPERVISOR_NUM) ||
        (WdgM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return;
    }
    WdgM_Entities[SupervisorId].logicalCondition = Condition;
    if (Condition == TRUE) {
        WdgM_Entities[SupervisorId].faultLatched = FALSE;
        WdgM_Entities[SupervisorId].status = WDGM_LOCAL_STATUS_OK;
    } else if (WdgM_Entities[SupervisorId].faultLatched == FALSE) {
        WdgM_TriggerFault(SupervisorId);
    } else {
        /* Fault already reported. */
    }
}

Std_ReturnType WdgM_CheckpointReached(WdgM_SupervisedEntityIdType seId,
                                     uint8 checkpointId)
{
    if ((seId >= (WdgM_SupervisedEntityIdType)WDGM_NUM_ENTITIES) ||
        (WdgM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((checkpointId < WDGM_CHECKPOINT_MIN) ||
        (checkpointId > WDGM_CHECKPOINT_MAX)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (WdgM_Entities[seId].status == WDGM_LOCAL_STATUS_DEACTIVATED) {
        return E_NOT_OK;
    }
    WdgM_Entities[seId].aliveTimerMs = 0U;
    WdgM_Entities[seId].deadlineActive = FALSE;
    WdgM_Entities[seId].failedCount = 0U;
    WdgM_Entities[seId].faultLatched = FALSE;
    WdgM_Entities[seId].status = WDGM_LOCAL_STATUS_OK;
    return E_OK;
}

Std_ReturnType WdgM_SetMode(WdgM_ModeType mode)
{
    if (mode > WDGM_MODE_FAST) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE,
                       BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }
    WdgM_Mode = mode;
    return E_OK;
}

Std_ReturnType WdgM_GetMode(WdgM_ModeType *mode)
{
    if (mode == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *mode = WdgM_Mode;
    return E_OK;
}

Std_ReturnType WdgM_GetLocalStatus(WdgM_SupervisedEntityIdType seId,
                                   WdgM_LocalStatusType *status)
{
    if ((seId >= (WdgM_SupervisedEntityIdType)WDGM_NUM_ENTITIES) ||
        (status == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    *status = WdgM_Entities[seId].status;
    return E_OK;
}

Std_ReturnType WdgM_PerformReset(void)
{
    WdgM_Hal_TriggerWatchdog();
    return E_OK;
}

void WdgM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_WDGM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
