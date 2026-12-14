/**
 * @file    BswM.c
 * @brief   BswM 实现：模式请求位图 + 规则仲裁。
 */

#include "BswM.h"
#include "ComM.h"
#include "EcuM.h"
#include "Dcm.h"
#include "Det.h"

#define BSWM_MAX_REQUESTERS     ((uint8)8U)
#define BSWM_NUM_RULES          ((uint8)6U)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint32 BswM_RequestBitmap[BSWM_MAX_REQUESTERS];
static BswM_ModeType BswM_CurrentMode;
static uint32 BswM_LastExecuted;
static boolean BswM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/* 规则表：优先级越小越先执行。 */
static const BswM_RuleType BswM_Rules[BSWM_NUM_RULES] = {
    { BSWM_MODE_SHUTDOWN,     0U, BswM_Action_Shutdown,     TRUE  },
    { BSWM_MODE_DIAG_SESSION, 1U, BswM_Action_DiagSession,  TRUE  },
    { BSWM_MODE_COM_FULL,     2U, BswM_Action_ComFull,      TRUE  },
    { BSWM_MODE_COM_NO,       3U, BswM_Action_ComNo,        FALSE },
    { BSWM_MODE_RUN,          4U, BswM_Action_Run,          FALSE },
    { BSWM_MODE_POST_RUN,     5U, BswM_Action_PostRun,      FALSE }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

void BswM_Action_Run(void)
{
    (void)EcuM_RequestRUN(0U);
}

void BswM_Action_PostRun(void)
{
    (void)EcuM_RequestPOST_RUN(0U);
}

void BswM_Action_Shutdown(void)
{
    (void)EcuM_SelectShutdownTarget(ECUM_SHUTDOWN_TARGET_OFF, 0U);
}

void BswM_Action_ComFull(void)
{
    (void)ComM_RequestComMode(0U, COMM_FULL_COMMUNICATION);
}

void BswM_Action_ComNo(void)
{
    (void)ComM_RequestComMode(0U, COMM_NO_COMMUNICATION);
}

void BswM_Action_DiagSession(void)
{
    (void)Dcm_SetActiveSession(DCM_DEFAULT_SESSION);
}

/**
 * @brief  判断某个模式是否被任一请求方请求。
 */
static boolean BswM_IsModeRequested(BswM_ModeType mode)
{
    uint8 i;

    for (i = 0U; i < BSWM_MAX_REQUESTERS; ++i) {
        if ((BswM_RequestBitmap[i] & (1UL << mode)) != 0UL) {
            return TRUE;
        }
    }
    return FALSE;
}

void BswM_Init(void)
{
    uint8 i;

    for (i = 0U; i < BSWM_MAX_REQUESTERS; ++i) {
        BswM_RequestBitmap[i] = 0UL;
    }
    BswM_CurrentMode = BSWM_MODE_RUN;
    BswM_LastExecuted = 0UL;
    BswM_Initialized = TRUE;
}

void BswM_Deinit(void)
{
    BswM_Initialized = FALSE;
}

void BswM_MainFunction(void)
{
    uint8 i;
    boolean executed = FALSE;

    if (BswM_Initialized == FALSE) {
        return;
    }

    for (i = 0U; i < BSWM_NUM_RULES; ++i) {
        const BswM_RuleType *rule = &BswM_Rules[i];
        uint32 bit = (1UL << rule->requiredMode);

        if ((BswM_IsModeRequested(rule->requiredMode) == TRUE) &&
            ((BswM_LastExecuted & bit) == 0UL)) {
            if (rule->action != NULL_PTR) {
                rule->action();
            }
            BswM_LastExecuted |= bit;
            BswM_CurrentMode = rule->requiredMode;
            executed = TRUE;
            if (rule->immediate == FALSE) {
                break;
            }
        } else if (BswM_IsModeRequested(rule->requiredMode) == FALSE) {
            BswM_LastExecuted &= ~bit;
        } else {
            /* 已执行且仍被请求：保持。 */
        }
    }

    (void)executed;
}

Std_ReturnType BswM_RequestMode(uint8 requester, BswM_ModeType mode)
{
    if (requester >= BSWM_MAX_REQUESTERS) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWM, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (mode >= 32U) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWM, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }

    BswM_RequestBitmap[requester] |= (1UL << mode);
    return E_OK;
}

Std_ReturnType BswM_ReleaseMode(uint8 requester, BswM_ModeType mode)
{
    if ((requester >= BSWM_MAX_REQUESTERS) || (mode >= 32U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWM, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    BswM_RequestBitmap[requester] &= ~(1UL << mode);
    return E_OK;
}

uint32 BswM_GetModeRequests(void)
{
    uint32 all = 0UL;
    uint8 i;

    for (i = 0U; i < BSWM_MAX_REQUESTERS; ++i) {
        all |= BswM_RequestBitmap[i];
    }
    return all;
}

BswM_ModeType BswM_GetCurrentMode(void)
{
    return BswM_CurrentMode;
}

void BswM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_BSWM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
