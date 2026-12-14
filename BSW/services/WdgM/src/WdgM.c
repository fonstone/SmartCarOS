/**
 * @file    WdgM.c
 * @brief   WdgM 实现：Alive/Deadline 监督 + 失败容忍 + 复位。
 */

#include "WdgM.h"
#include "Det.h"

#define WDGM_NUM_ENTITIES       ((uint16)4U)
#define WDGM_ALIVE_EXPECTED     ((uint8)16U)
#define WDGM_DEADLINE_CYCLES    ((uint16)50U)
#define WDGM_FAILED_TOLERANCE   ((uint8)3U)
#define WDGM_CHECKPOINT_MIN     ((uint8)1U)
#define WDGM_CHECKPOINT_MAX     ((uint8)32U)

typedef struct WdgM_EntityType_tag {
    uint8  aliveCounter;
    uint8  aliveRef;
    uint16 deadlineTimer;
    uint8  failedCount;
    WdgM_LocalStatusType status;
    boolean checkpointSeen;
} WdgM_EntityType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static WdgM_EntityType WdgM_Entities[WDGM_NUM_ENTITIES];
static WdgM_ModeType WdgM_Mode;
static boolean WdgM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define WDGM_WEAK   __attribute__((weak))
#else
#define WDGM_WEAK
#endif

WDGM_WEAK void WdgM_Hal_TriggerWatchdog(void)
{
    /* 目标板写入看门狗服务寄存器。 */
}

void WdgM_Init(void)
{
    uint16 i;

    for (i = 0U; i < WDGM_NUM_ENTITIES; ++i) {
        WdgM_Entities[i].aliveCounter = 0U;
        WdgM_Entities[i].aliveRef = 1U;
        WdgM_Entities[i].deadlineTimer = 0U;
        WdgM_Entities[i].failedCount = 0U;
        WdgM_Entities[i].status = WDGM_LOCAL_STATUS_OK;
        WdgM_Entities[i].checkpointSeen = FALSE;
    }
    WdgM_Mode = WDGM_MODE_SLOW;
    WdgM_Initialized = TRUE;
}

void WdgM_MainFunction(void)
{
    uint16 i;

    if (WdgM_Initialized == FALSE) {
        return;
    }

    for (i = 0U; i < WDGM_NUM_ENTITIES; ++i) {
        if (WdgM_Entities[i].status == WDGM_LOCAL_STATUS_DEACTIVATED) {
            continue;
        }

        ++WdgM_Entities[i].deadlineTimer;

        /* Alive 监督：每个周期必须上报一次检查点。 */
        if (WdgM_Entities[i].checkpointSeen == FALSE) {
            if (WdgM_Entities[i].failedCount < (uint8)0xFFU) {
                ++WdgM_Entities[i].failedCount;
            }
        } else {
            WdgM_Entities[i].checkpointSeen = FALSE;
        }

        if (WdgM_Entities[i].deadlineTimer > WDGM_DEADLINE_CYCLES) {
            WdgM_Entities[i].status = WDGM_LOCAL_STATUS_EXPIRED;
            (void)WdgM_PerformReset();
        } else if (WdgM_Entities[i].failedCount >= WDGM_FAILED_TOLERANCE) {
            WdgM_Entities[i].status = WDGM_LOCAL_STATUS_FAILED;
        } else {
            /* 保持当前状态。 */
        }
    }

    WdgM_Hal_TriggerWatchdog();
}

Std_ReturnType WdgM_CheckpointReached(WdgM_SupervisedEntityIdType seId,
                                     uint8 checkpointId)
{
    if ((seId >= WDGM_NUM_ENTITIES) || (WdgM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((checkpointId < WDGM_CHECKPOINT_MIN) || (checkpointId > WDGM_CHECKPOINT_MAX)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    if (WdgM_Entities[seId].status == WDGM_LOCAL_STATUS_DEACTIVATED) {
        return E_NOT_OK;
    }

    ++WdgM_Entities[seId].aliveCounter;
    if (WdgM_Entities[seId].aliveCounter >= WDGM_ALIVE_EXPECTED) {
        WdgM_Entities[seId].aliveCounter = 0U;
        WdgM_Entities[seId].aliveRef =
            (uint8)((WdgM_Entities[seId].aliveRef + 1U) % WDGM_ALIVE_EXPECTED);
    }

    WdgM_Entities[seId].checkpointSeen = TRUE;
    WdgM_Entities[seId].deadlineTimer = 0U;
    if (WdgM_Entities[seId].failedCount > 0U) {
        --WdgM_Entities[seId].failedCount;
    }
    if (WdgM_Entities[seId].failedCount == 0U) {
        WdgM_Entities[seId].status = WDGM_LOCAL_STATUS_OK;
    }

    return E_OK;
}

Std_ReturnType WdgM_SetMode(WdgM_ModeType mode)
{
    if (mode > WDGM_MODE_FAST) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }
    WdgM_Mode = mode;
    return E_OK;
}

Std_ReturnType WdgM_GetMode(WdgM_ModeType *mode)
{
    if (mode == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *mode = WdgM_Mode;
    return E_OK;
}

Std_ReturnType WdgM_GetLocalStatus(WdgM_SupervisedEntityIdType seId,
                                   WdgM_LocalStatusType *status)
{
    if ((seId >= WDGM_NUM_ENTITIES) || (status == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    *status = WdgM_Entities[seId].status;
    return E_OK;
}

Std_ReturnType WdgM_PerformReset(void)
{
    WdgM_Hal_TriggerWatchdog();

    /* 目标板在此执行 MCU 复位；主机测试仅返回成功。 */
    return E_OK;
}

void WdgM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_WDGM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_WDGM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
