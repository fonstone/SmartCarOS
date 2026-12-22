/**
 * @file    BswM.c
 * @brief   BswM implementation: condition/action rule engine, priority
 *          arbitration, edge triggering and mode request bitmaps.
 */

#include "BswM.h"
#include "ComM.h"
#include "CanSM.h"
#include "EcuM.h"
#include "Dcm.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint32 BswM_RequestBitmap[BSWM_MAX_REQUESTERS];
static uint32 BswM_ExternalRequestMask;
static BswM_ModeType BswM_CurrentMode;
static uint8 BswM_LastActiveRule[BSWM_MAX_RULE_NUM];
static const BswM_RuleType *BswM_ActiveRules = BswM_RuleTable;
static uint8 BswM_ActiveRuleCount = BSWM_MAX_RULE_NUM;
static boolean BswM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define BSWM_WEAK   __attribute__((weak))
#else
#define BSWM_WEAK
#endif

static boolean BswM_IsModeRequested(BswM_ModeType mode)
{
    uint8 i;

    if (mode >= 32U) {
        return FALSE;
    }
    if ((BswM_ExternalRequestMask & (1UL << mode)) != 0UL) {
        return TRUE;
    }
    for (i = 0U; i < BSWM_MAX_REQUESTERS; ++i) {
        if ((BswM_RequestBitmap[i] & (1UL << mode)) != 0UL) {
            return TRUE;
        }
    }
    return FALSE;
}

static boolean BswM_Cond_Shutdown(void)
{
    return BswM_IsModeRequested(BSWM_MODE_SHUTDOWN);
}

static boolean BswM_Cond_DiagSession(void)
{
    return BswM_IsModeRequested(BSWM_MODE_DIAG_SESSION);
}

static boolean BswM_Cond_ComFull(void)
{
    return BswM_IsModeRequested(BSWM_MODE_COM_FULL);
}

static boolean BswM_Cond_ComNo(void)
{
    return BswM_IsModeRequested(BSWM_MODE_COM_NO);
}

static boolean BswM_Cond_Run(void)
{
    return BswM_IsModeRequested(BSWM_MODE_RUN);
}

static boolean BswM_Cond_PostRun(void)
{
    return BswM_IsModeRequested(BSWM_MODE_POST_RUN);
}

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/* Priority 0 is the highest priority. */
BSWM_WEAK const BswM_RuleType BswM_RuleTable[BSWM_MAX_RULE_NUM] = {
    { BswM_Cond_Shutdown, BswM_Action_Shutdown, 0U, TRUE,
      BSWM_MODE_SHUTDOWN, NULL, FALSE },
    { BswM_Cond_DiagSession, BswM_Action_DiagSession, 1U, TRUE,
      BSWM_MODE_DIAG_SESSION, NULL, FALSE },
    { BswM_Cond_ComFull, BswM_Action_ComFull, 2U, TRUE,
      BSWM_MODE_COM_FULL, NULL, FALSE },
    { BswM_Cond_ComNo, BswM_Action_ComNo, 3U, FALSE,
      BSWM_MODE_COM_NO, NULL, FALSE },
    { BswM_Cond_Run, BswM_Action_Run, 4U, TRUE,
      BSWM_MODE_RUN, NULL, FALSE },
    { BswM_Cond_PostRun, BswM_Action_PostRun, 5U, TRUE,
      BSWM_MODE_POST_RUN, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE },
    { NULL, NULL, 0U, FALSE, 0U, NULL, FALSE }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

void BswM_Action_Run(void)
{
    (void)EcuM_RequestRUN_User(0U);
}

void BswM_Action_PostRun(void)
{
    (void)EcuM_RequestPOST_RUN(0U);
}

void BswM_Action_Shutdown(void)
{
    (void)EcuM_SelectShutdownTarget(ECUM_SHUTDOWN_TARGET_OFF, 0U);
    (void)EcuM_GoDown(0U);
}

void BswM_Action_ComFull(void)
{
    (void)ComM_RequestComMode(0U, COMM_FULL_COMMUNICATION);
    (void)CanSM_RequestComMode(0U, COMM_FULL_COMMUNICATION);
}

void BswM_Action_ComNo(void)
{
    (void)ComM_RequestComMode(0U, COMM_NO_COMMUNICATION);
    (void)CanSM_RequestComMode(0U, COMM_NO_COMMUNICATION);
}

void BswM_Action_DiagSession(void)
{
    (void)Dcm_SetActiveSession(DCM_DEFAULT_SESSION);
}

static void BswM_ExecuteRule(const BswM_RuleType *pRule)
{
    if (pRule->pActionList != NULL_PTR) {
        pRule->pActionList();
    } else if (pRule->action != NULL_PTR) {
        pRule->action();
    } else {
        /* No action configured. */
    }
}

void BswM_Init(void)
{
    uint8 i;

    for (i = 0U; i < BSWM_MAX_REQUESTERS; ++i) {
        BswM_RequestBitmap[i] = 0UL;
    }
    for (i = 0U; i < BSWM_MAX_RULE_NUM; ++i) {
        BswM_LastActiveRule[i] = 0U;
    }
    BswM_ExternalRequestMask = 0UL;
    BswM_CurrentMode = BSWM_MODE_RUN;
    BswM_ActiveRules = BswM_RuleTable;
    BswM_ActiveRuleCount = BSWM_MAX_RULE_NUM;
    BswM_Initialized = TRUE;
}

void BswM_Deinit(void)
{
    BswM_Initialized = FALSE;
}

Std_ReturnType BswM_SetRuleTable(const BswM_RuleType *pRules, uint8 count)
{
    uint8 i;

    if ((pRules == NULL_PTR) || (count > BSWM_MAX_RULE_NUM)) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWM, BSW_API_SET_MODE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    BswM_ActiveRules = pRules;
    BswM_ActiveRuleCount = count;
    for (i = 0U; i < BSWM_MAX_RULE_NUM; ++i) {
        BswM_LastActiveRule[i] = 0U;
    }
    return E_OK;
}

void BswM_MainFunction(void)
{
    uint8 i;
    uint8 best = 0xFFU;
    uint8 bestPriority = 0xFFU;
    boolean bestRunOnce = FALSE;
    const BswM_RuleType *pBest = NULL_PTR;

    if (BswM_Initialized == FALSE) {
        return;
    }
    if (EcuM_IsInitialized() == TRUE) {
        EcuM_StateType state = EcuM_GetState();
        if ((state != ECUM_STATE_RUN) && (state != ECUM_STATE_POST_OS)) {
            return;
        }
    }

    for (i = 0U; i < BswM_ActiveRuleCount; ++i) {
        const BswM_RuleType *pRule = &BswM_ActiveRules[i];
        boolean conditionMet;

        if ((pRule->pCondition == NULL_PTR) &&
            (pRule->pActionList == NULL_PTR) &&
            (pRule->action == NULL_PTR)) {
            continue;
        }
        if (pRule->pCondition != NULL_PTR) {
            conditionMet = pRule->pCondition();
        } else {
            conditionMet = BswM_IsModeRequested(pRule->requiredMode);
        }
        if (conditionMet == TRUE) {
            if ((best == 0xFFU) || (pRule->priority < bestPriority)) {
                best = i;
                bestPriority = pRule->priority;
                bestRunOnce = pRule->runOnce;
                pBest = pRule;
            }
        } else {
            BswM_LastActiveRule[i] = 0U;
        }
    }

    if (pBest != NULL_PTR) {
        if (!((bestRunOnce == TRUE) &&
              (BswM_LastActiveRule[best] != 0U))) {
            BswM_ExecuteRule(pBest);
            if (pBest->requiredMode < 32U) {
                BswM_CurrentMode = pBest->requiredMode;
            }
        }
        BswM_LastActiveRule[best] = 1U;
    }
}

Std_ReturnType BswM_RequestMode(uint16 ModeId, boolean Request)
{
    if (ModeId >= 32U) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWM, BSW_API_SET_MODE,
                       BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }
    if (Request == TRUE) {
        BswM_ExternalRequestMask |= (1UL << ModeId);
    } else {
        BswM_ExternalRequestMask &= ~(1UL << ModeId);
    }
    return E_OK;
}

Std_ReturnType BswM_RequestModeByRequester(uint8 requester,
                                           BswM_ModeType mode)
{
    if ((requester >= BSWM_MAX_REQUESTERS) || (mode >= 32U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    BswM_RequestBitmap[requester] |= (1UL << mode);
    return E_OK;
}

Std_ReturnType BswM_ReleaseMode(uint8 requester, BswM_ModeType mode)
{
    if ((requester >= BSWM_MAX_REQUESTERS) || (mode >= 32U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    BswM_RequestBitmap[requester] &= ~(1UL << mode);
    return E_OK;
}

uint32 BswM_GetModeRequests(void)
{
    uint32 all = BswM_ExternalRequestMask;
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
        BSW_DET_REPORT(BSW_MODULE_ID_BSWM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_BSWM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
