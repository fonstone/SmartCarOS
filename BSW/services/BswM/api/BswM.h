/**
 * @file    BswM.h
 * @brief   SmartCarOs BSW mode manager: condition/action rule engine with
 *          priority arbitration, edge triggering and multi-requester modes.
 */

#ifndef BSWM_H
#define BSWM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Mode number (0..31). */
typedef uint8 BswM_ModeType;
/** @brief Rule number. */
typedef uint8 BswM_RuleIdType;

#define BSWM_MAX_RULE_NUM       ((uint8)16U)
#define BSWM_MAX_REQUESTERS     ((uint8)8U)

#define BSWM_MODE_RUN           ((BswM_ModeType)0U)
#define BSWM_MODE_POST_RUN      ((BswM_ModeType)1U)
#define BSWM_MODE_SHUTDOWN      ((BswM_ModeType)2U)
#define BSWM_MODE_COM_FULL      ((BswM_ModeType)3U)
#define BSWM_MODE_COM_NO        ((BswM_ModeType)4U)
#define BSWM_MODE_DIAG_SESSION  ((BswM_ModeType)5U)

typedef void (*BswM_ActionType)(void);
typedef boolean (*BswM_ConditionType)(void);
typedef void (*BswM_ActionListType)(void);

/** @brief Rule descriptor: condition/action list, priority, edge flag. */
typedef struct BswM_RuleType_tag {
    BswM_ConditionType  pCondition;
    BswM_ActionListType pActionList;
    uint8               priority;
    boolean             runOnce;
    /* Compatibility fields for earlier requiredMode/action rules. */
    BswM_ModeType       requiredMode;
    BswM_ActionType     action;
    boolean             immediate;
} BswM_RuleType;

/** @brief Rule table (weak default, integration/test may override). */
extern const BswM_RuleType BswM_RuleTable[BSWM_MAX_RULE_NUM];

void BswM_Init(void);
void BswM_Deinit(void);
void BswM_MainFunction(void);
/** @brief Override the active rule table (integration/configuration). */
Std_ReturnType BswM_SetRuleTable(const BswM_RuleType *pRules, uint8 count);

/** @brief Specification mode request API: request/release a mode id. */
Std_ReturnType BswM_RequestMode(uint16 ModeId, boolean Request);
/** @brief AUTOSAR multi-requester request and release compatibility APIs. */
Std_ReturnType BswM_RequestModeByRequester(uint8 requester,
                                           BswM_ModeType mode);
Std_ReturnType BswM_ReleaseMode(uint8 requester, BswM_ModeType mode);
uint32 BswM_GetModeRequests(void);
BswM_ModeType BswM_GetCurrentMode(void);

/* Default actions (can be replaced by integration). */
void BswM_Action_Run(void);
void BswM_Action_PostRun(void);
void BswM_Action_Shutdown(void);
void BswM_Action_ComFull(void);
void BswM_Action_ComNo(void);
void BswM_Action_DiagSession(void);

void BswM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* BSWM_H */
