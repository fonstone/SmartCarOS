/**
 * @file    EcuM.h
 * @brief   SmartCarOs ECU state manager: staged initialization, RUN/POST_RUN
 *          arbitration, wakeup sources, sleep and shutdown flow.
 */

#ifndef ECUM_H
#define ECUM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief ECU state (AUTOSAR CP aligned 8-state flow). */
typedef uint8 EcuM_StateType;
#define ECUM_STATE_OFF              ((EcuM_StateType)0U)
#define ECUM_STATE_PRE_OS           ((EcuM_StateType)1U)
#define ECUM_STATE_START_OS         ((EcuM_StateType)2U)
#define ECUM_STATE_POST_OS          ((EcuM_StateType)3U)
#define ECUM_STATE_RUN              ((EcuM_StateType)4U)
#define ECUM_STATE_POST_RUN         ((EcuM_StateType)5U)
#define ECUM_STATE_PREPARE_SLEEP    ((EcuM_StateType)6U)
#define ECUM_STATE_SLEEP            ((EcuM_StateType)7U)

/* Compatibility aliases for the earlier SmartCarOs state names. */
#define ECUM_STATE_STARTUP          ECUM_STATE_PRE_OS
#define ECUM_STATE_SHUTDOWN         ECUM_STATE_PREPARE_SLEEP

/** @brief Shutdown target. */
typedef uint8 EcuM_ShutdownTargetType;
#define ECUM_SHUTDOWN_TARGET_SLEEP  ((EcuM_ShutdownTargetType)0U)
#define ECUM_SHUTDOWN_TARGET_RESET  ((EcuM_ShutdownTargetType)1U)
#define ECUM_SHUTDOWN_TARGET_OFF    ((EcuM_ShutdownTargetType)2U)

/** @brief Wakeup source mask. */
typedef uint32 EcuM_WakeupSourceType;
#define ECUM_WAKEUP_CAN             ((EcuM_WakeupSourceType)(1UL << 0U))
#define ECUM_WAKEUP_ETH             ((EcuM_WakeupSourceType)(1UL << 1U))
#define ECUM_WAKEUP_PIN             ((EcuM_WakeupSourceType)(1UL << 2U))
#define ECUM_WAKEUP_RTC             ((EcuM_WakeupSourceType)(1UL << 3U))

#define ECUM_MAX_USERS              ((uint8)8U)

/** @brief Compatibility full initialization (PreOS + StartOS + PostOS). */
void EcuM_Init(void);
/** @brief PreOS stage: low-level hardware, storage, early watchdog. */
void EcuM_Init_PreOS(void);
/** @brief StartOS stage transition hook. */
void EcuM_StartOS(void);
/** @brief PostOS stage: communication, diagnostics, security, monitoring. */
void EcuM_Init_PostOS(void);
/** @brief Compatibility PostOS entry used by legacy callers. */
void EcuM_StartupTwo(void);
/** @brief Periodic state machine. */
void EcuM_MainFunction(void);

/** @brief RUN/POST_RUN requests (legacy user-specific APIs). */
Std_ReturnType EcuM_RequestRUN_User(uint8 user);
Std_ReturnType EcuM_ReleaseRUN_User(uint8 user);
Std_ReturnType EcuM_RequestRUN_Default(void);
Std_ReturnType EcuM_ReleaseRUN_Default(void);

#define ECUM_RUN_PICK(_1, _2, NAME, ...) NAME
#define ECUM_REQ_ZERO(defaultFn) defaultFn()
#define ECUM_REQ_ONE(defaultFn, arg) EcuM_RequestRUN_User(arg)
#define ECUM_REL_ZERO(defaultFn) defaultFn()
#define ECUM_REL_ONE(defaultFn, arg) EcuM_ReleaseRUN_User(arg)
#define ECUM_REQ_DISPATCH(...) \
    ECUM_RUN_PICK(__VA_ARGS__, ECUM_REQ_ONE, ECUM_REQ_ZERO)(__VA_ARGS__)
#define ECUM_REL_DISPATCH(...) \
    ECUM_RUN_PICK(__VA_ARGS__, ECUM_REL_ONE, ECUM_REL_ZERO)(__VA_ARGS__)
#define EcuM_RequestRUN(...) \
    ECUM_REQ_DISPATCH(EcuM_RequestRUN_Default __VA_OPT__(,) __VA_ARGS__)
#define EcuM_ReleaseRUN(...) \
    ECUM_REL_DISPATCH(EcuM_ReleaseRUN_Default __VA_OPT__(,) __VA_ARGS__)

Std_ReturnType EcuM_RequestPOST_RUN(uint8 user);
Std_ReturnType EcuM_ReleasePOST_RUN(uint8 user);

/** @brief State and initialization queries. */
EcuM_StateType EcuM_GetState(void);
boolean EcuM_IsInitialized(void);

/** @brief Shutdown target selection and shutdown control. */
Std_ReturnType EcuM_SelectShutdownTarget(EcuM_ShutdownTargetType target,
                                         uint8 mode);
Std_ReturnType EcuM_GoDown(uint8 caller);
void EcuM_Shutdown(void);
void EcuM_GoSleep(void);

/** @brief Wakeup source management. */
Std_ReturnType EcuM_SelectWakeupSource(EcuM_WakeupSourceType source);
void EcuM_SetWakeupSource(EcuM_WakeupSourceType source);
EcuM_WakeupSourceType EcuM_GetWakeupSource(void);
Std_ReturnType EcuM_CheckWakeup(EcuM_WakeupSourceType source);
boolean EcuM_IsWakeupSourceValid(EcuM_WakeupSourceType source);
void EcuM_Wakeup(EcuM_WakeupSourceType WakeupSource);

/** @brief Weak target HAL hooks. */
void EcuM_Hal_StartOS(void);
void EcuM_Hal_EnterSleep(void);
void EcuM_Hal_ExitSleep(void);
void EcuM_Hal_SetPeripheralClock(boolean enable);

/** @brief Version information. */
void EcuM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* ECUM_H */
