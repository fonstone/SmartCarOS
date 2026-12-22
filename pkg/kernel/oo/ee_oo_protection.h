/**
 * @file    ee_oo_protection.h
 * @brief   SmartCarOs OS-Application protection, protection hooks and
 *          service protection APIs.
 */

#ifndef OSEE_OO_PROTECTION_H
#define OSEE_OO_PROTECTION_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK))
#define OSEE_HAS_PROTECTION_API 1

#ifndef OSEE_APPLICATION_TYPE
#define OSEE_APPLICATION_TYPE   VAR(unsigned char, TYPEDEF)
#endif
typedef OSEE_APPLICATION_TYPE   ApplicationType;

#ifndef OS_APPL_CODE
#define OS_APPL_CODE
#endif
#define INVALID_APPLICATION     ((ApplicationType)-1)

/** @brief Access type bit masks. */
typedef OsEE_reg OsEE_AccessMask;
#define OSEE_ACCESS_NONE        ((OsEE_AccessMask)0x00000000UL)
#define OSEE_ACCESS_READ        ((OsEE_AccessMask)0x00000001UL)
#define OSEE_ACCESS_WRITE       ((OsEE_AccessMask)0x00000002UL)
#define OSEE_ACCESS_EXEC        ((OsEE_AccessMask)0x00000004UL)
#define OSEE_ACCESS_STACK       ((OsEE_AccessMask)0x00000008UL)
#define OSEE_ACCESS_GLOBAL      ((OsEE_AccessMask)0x80000000UL)

/** @brief OS-Application states. */
typedef enum OsEE_AppState_tag {
    OSEE_APP_TERMINATED = 0,
    OSEE_APP_RUNNING,
    OSEE_APP_RESTARTING,
    OSEE_APP_ACCESSIBLE
} OsEE_AppState;

/** @brief Per-application runtime control block. */
typedef struct OsEE_AppCB_tag {
    VAR(OsEE_AppState, TYPEDEF)     state;
    VAR(OsEE_reg, TYPEDEF)          trusted_func_calls_counter;
    VAR(OsEE_bool, TYPEDEF)         is_tp_delayed;
} OsEE_AppCB;

/** @brief Per-application constant descriptor block. */
typedef struct OsEE_AppDB_tag {
    VAR(OsEE_AccessMask, TYPEDEF)   access_mask;
    VAR(OsEE_bool, TYPEDEF)         is_trusted;
    VAR(OsEE_bool, TYPEDEF)         is_memory_protected;
    VAR(CoreIdType, TYPEDEF)        core_id;
    VAR(unsigned char, TYPEDEF)     app_asil;
    P2FUNC(void, OS_APPL_CODE,      startup_hook)(void);
    P2FUNC(void, OS_APPL_CODE,      shutdown_hook)(void);
    P2FUNC(void, OS_APPL_CODE,      error_hook)(void);
} OSEE_CONST OsEE_AppDB;

/** @brief Trusted function index. */
typedef uint8_t TrustedFunctionIndexType;
#define INVALID_TRUSTED_FUNCTION    ((TrustedFunctionIndexType)-1)

/** @brief Trusted function parameter. */
typedef union OsEE_TrustedFunctionParameter_tag {
    P2VAR(void, TYPEDEF, OS_APPL_DATA)  p_param;
    VAR(uint32_t, TYPEDEF)              num_param;
} OsEE_TrustedFunctionParameter;

/** @brief ProtectionHook policy return type. */
typedef enum OsEE_ProtectionReturnType_tag {
    OSEE_PROTECTION_IGNORE = 0,
    OSEE_PROTECTION_TERMINATE_TASK,
    OSEE_PROTECTION_TERMINATE_APPLICATION,
    OSEE_PROTECTION_RESTART_APPLICATION,
    OSEE_PROTECTION_SHUTDOWN,
    OSEE_PROTECTION_SHUTDOWN_ALL_CORES,
    OSEE_PROTECTION_RESTART_SYSTEM
} OsEE_ProtectionReturnType;

typedef OsEE_ProtectionReturnType ProtectionHookReturnType;

/* Specification aliases for the protection policy names. */
#ifndef PRO_IGNORE
#define PRO_IGNORE                  OSEE_PROTECTION_IGNORE
#endif
#ifndef PRO_TERMINATE_TASK
#define PRO_TERMINATE_TASK          OSEE_PROTECTION_TERMINATE_TASK
#endif
#ifndef PRO_TERMINATE_APPL
#define PRO_TERMINATE_APPL          OSEE_PROTECTION_TERMINATE_APPLICATION
#endif
#ifndef PRO_RESTART
#define PRO_RESTART                 OSEE_PROTECTION_RESTART_SYSTEM
#endif
#ifndef PRO_SHUTDOWN
#define PRO_SHUTDOWN                OSEE_PROTECTION_SHUTDOWN
#endif

/** @brief ProtectionHook callback type. */
typedef ProtectionHookReturnType (*OsEE_ProtectionHookType)(StatusType error);
/** @brief Application-level error hook callback type. */
typedef void (*OsEE_ApplicationHookType)(ApplicationType app, StatusType error);
/** @brief User hook callback type. */
typedef void (*OsEE_UserHookType)(StatusType error);

/** @brief Initialize application states and hook registries. */
void osEE_protection_init(void);

/** @brief Terminate all OS-Applications during shutdown. */
void osEE_app_shutdown_all(StatusType error);

/** @brief Multi-argument protection error entry point. */
StatusType osEE_ar_call_protection_error(StatusType error,
                                         uint32_t param1,
                                         uint32_t param2);

/*
 * Compatibility selector: supports both the historical single-argument call
 * and the specification three-argument call without overloading in C.
 */
#define OSEE_PROTECTION_ERROR_SELECT(_1, _2, _3, NAME, ...) NAME
#define OSEE_PROTECTION_ERROR_ONE(error) \
    osEE_ar_call_protection_error((error), 0U, 0U)
#define OSEE_PROTECTION_ERROR_INVALID2(...) OSEE_PROTECTION_ERROR_ONE(0)
#define osEE_ar_call_protection_error(...) \
    OSEE_PROTECTION_ERROR_SELECT(__VA_ARGS__, \
        osEE_ar_call_protection_error, \
        OSEE_PROTECTION_ERROR_INVALID2, \
        OSEE_PROTECTION_ERROR_ONE)(__VA_ARGS__)

/** @brief Hook registration (NULL restores the weak/default hook). */
StatusType osEE_register_protection_hook(OsEE_ProtectionHookType hook);
StatusType osEE_register_application_hook(ApplicationType app,
                                          OsEE_ApplicationHookType hook);
StatusType osEE_register_user_hook(OsEE_UserHookType hook);

/** @brief Invoke registered application/user hooks with reentry guard. */
void osEE_call_application_hook(ApplicationType app, StatusType error);
void osEE_call_user_hook(StatusType error);

/** @brief Weak BSW bridge hooks (overridden by integration builds/tests). */
void osEE_protection_hal_dem_report(StatusType error);
void osEE_protection_hal_dlt_report(StatusType error, uint32_t param1,
                                    uint32_t param2);

/** @brief Run a task function under memory protection (weak default). */
void osEE_hal_mp_run_task_func(P2FUNC(void, TYPEDEF, f)(void));

/** @brief Object/application access checks. */
OsEE_bool osEE_check_app_object_access(ApplicationType app_id,
                                       OsEE_AccessMask mask);
ApplicationType osEE_get_current_application_id(void);
OsEE_AppState osEE_get_application_state(ApplicationType app_id);
StatusType osEE_terminate_application(ApplicationType app_id);
StatusType osEE_allow_access(ApplicationType app_id);
StatusType osEE_call_trusted_function(TrustedFunctionIndexType index,
                                      OsEE_TrustedFunctionParameter param);

/** @brief Service protection types. */
typedef OsEE_AccessMask     AccessType;
typedef uint8_t             RestartType;
#define OSEE_NO_RESTART     ((RestartType)0U)
#define OSEE_RESTART        ((RestartType)1U)
typedef OsEE_addr           MemoryStartAddressType;
typedef MemSize             MemorySizeType;
typedef P2VAR(OsEE_TrustedFunctionParameter, TYPEDEF, OS_APPL_DATA)
  TrustedFunctionParameterRefType;

/** @brief Trusted function descriptor. */
typedef struct OsEE_TrustedFunctionType_tag {
    ApplicationType owner;
    P2FUNC(void, OS_APPL_CODE, func)(TrustedFunctionParameterRefType);
    OsEE_bool used;
} OsEE_TrustedFunctionType;

#ifndef OSEE_TRUSTED_FUNCTION_NUMBER
#define OSEE_TRUSTED_FUNCTION_NUMBER    8U
#endif

StatusType osEE_trusted_function_register(TrustedFunctionIndexType index,
                                          ApplicationType owner,
                                          P2FUNC(void, OS_APPL_CODE, func)
                                            (TrustedFunctionParameterRefType));

/* AUTOSAR service protection public API. */
FUNC(StatusType, OS_CODE) CheckObjectAccess(ApplicationType Application,
                                            ObjectIDType Object,
                                            AccessType Access);
FUNC(StatusType, OS_CODE) CheckObjectOwnership(ApplicationType Application,
                                               ObjectIDType Object);
FUNC(StatusType, OS_CODE) CheckTaskMemoryAccess(TaskType TaskID,
                                                MemoryStartAddressType Address,
                                                MemorySizeType Size,
                                                AccessType Access);
FUNC(StatusType, OS_CODE) CheckISRMemoryAccess(ISRType ISRID,
                                               MemoryStartAddressType Address,
                                               MemorySizeType Size,
                                               AccessType Access);
FUNC(ApplicationType, OS_CODE) GetApplicationID(TaskType TaskID);
FUNC(ApplicationType, OS_CODE) GetCurrentApplicationID(void);
FUNC(StatusType, OS_CODE) TerminateApplication(ApplicationType Application,
                                               RestartType RestartOption);
FUNC(StatusType, OS_CODE) AllowAccess(void);
FUNC(StatusType, OS_CODE) CallTrustedFunction(TrustedFunctionIndexType FunctionIndex,
                                              TrustedFunctionParameterRefType FunctionParams);

/* Peripheral access helpers for memory-protected builds. */
uint8_t  osEE_read_peripheral8(OsEE_addr addr);
uint16_t osEE_read_peripheral16(OsEE_addr addr);
uint32_t osEE_read_peripheral32(OsEE_addr addr);
void   osEE_write_peripheral8(OsEE_addr addr, uint8_t value);
void   osEE_write_peripheral16(OsEE_addr addr, uint16_t value);
void   osEE_write_peripheral32(OsEE_addr addr, uint32_t value);
void   osEE_modify_peripheral32(OsEE_addr addr, uint32_t mask, uint32_t value);

#endif /* memory/service/protection hook */

#endif /* OSEE_OO_PROTECTION_H */
