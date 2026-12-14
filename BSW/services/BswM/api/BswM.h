/**
 * @file    BswM.h
 * @brief   SmartCarOs 基础软件模式管理（BSW Mode Manager）。
 *
 * 规则引擎：Rule = {所需模式, 优先级, 动作}。多个请求方以位图请求模式，
 * MainFunction 按优先级选择首个满足且未执行的动作。
 */

#ifndef BSWM_H
#define BSWM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 模式号（0..31）。 */
typedef uint8 BswM_ModeType;
/** @brief 规则号。 */
typedef uint8 BswM_RuleIdType;

#define BSWM_MODE_RUN           ((BswM_ModeType)0U)
#define BSWM_MODE_POST_RUN      ((BswM_ModeType)1U)
#define BSWM_MODE_SHUTDOWN      ((BswM_ModeType)2U)
#define BSWM_MODE_COM_FULL      ((BswM_ModeType)3U)
#define BSWM_MODE_COM_NO        ((BswM_ModeType)4U)
#define BSWM_MODE_DIAG_SESSION  ((BswM_ModeType)5U)

/** @brief 动作函数原型。 */
typedef void (*BswM_ActionType)(void);

/** @brief 规则描述。 */
typedef struct BswM_RuleType_tag {
    BswM_ModeType  requiredMode;
    uint8          priority;
    BswM_ActionType action;
    boolean        immediate;
} BswM_RuleType;

/** @brief 初始化。 */
void BswM_Init(void);
/** @brief 反初始化。 */
void BswM_Deinit(void);
/** @brief 周期主函数。 */
void BswM_MainFunction(void);

/** @brief 请求模式。 */
Std_ReturnType BswM_RequestMode(uint8 requester, BswM_ModeType mode);
/** @brief 释放模式请求。 */
Std_ReturnType BswM_ReleaseMode(uint8 requester, BswM_ModeType mode);
/** @brief 读取当前模式位图。 */
uint32 BswM_GetModeRequests(void);
/** @brief 读取已生效模式。 */
BswM_ModeType BswM_GetCurrentMode(void);

/* 默认动作（可被集成方替换）。 */
void BswM_Action_Run(void);
void BswM_Action_PostRun(void);
void BswM_Action_Shutdown(void);
void BswM_Action_ComFull(void);
void BswM_Action_ComNo(void);
void BswM_Action_DiagSession(void);

/** @brief 读取版本信息。 */
void BswM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* BSWM_H */
