/**
 * @file    ee_oo_protection.h
 * @brief   SmartCarOs OS-Application protection, ACL, trusted functions,
 *          peripheral access and protection hook service interfaces.
 */

#ifndef OSEE_OO_PROTECTION_H
#define OSEE_OO_PROTECTION_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK)) || \
    (defined(OSEE_HAS_OS_APPLICATIONS)) || \
    (defined(OSEE_HAS_TRUSTED_FUNCTION)) || \
    (defined(OSEE_HAS_PERIPHERAL_PROTECTION))
#ifndef OSEE_HAS_PROTECTION_API
#define OSEE_HAS_PROTECTION_API 1
#endif
#endif

#ifdef OSEE_HAS_PROTECTION_API

#ifndef OSEE_BOOLEAN_TYPE
typedef OsEE_bool boolean;
#define OSEE_BOOLEAN_TYPE boolean
#endif

#ifndef OSEE_APPLICATION_TYPE
#define OSEE_APPLICATION_TYPE   VAR(unsigned char, TYPEDEF)
#endif
typedef OSEE_APPLICATION_TYPE   ApplicationType;

#ifndef OS_APPL_CODE
#define OS_APPL_CODE
#endif
typedef ISRType IsrType;
#define INVALID_APPLICATION     ((ApplicationType)-1U)

#ifndef OS_APP_MAX_NUM
#ifdef OSEE_APPLICATION_NUMBER
#define OS_APP_MAX_NUM          OSEE_APPLICATION_NUMBER
#else
#define OS_APP_MAX_NUM          8U
#endif
#endif
#ifndef OSEE_APPLICATION_NUMBER
#define OSEE_APPLICATION_NUMBER OS_APP_MAX_NUM
#endif
#ifndef OS_APP_KERNEL_ID
#define OS_APP_KERNEL_ID        ((ApplicationType)0U)
#endif

/** @brief Access type bit masks (application capabilities and check flags). */
typedef OsEE_reg OsEE_AccessMask;
#define OSEE_ACCESS_NONE        ((OsEE_AccessMask)0x00000000UL)
#define OSEE_ACCESS_READ        ((OsEE_AccessMask)0x00000001UL)
#define OSEE_ACCESS_WRITE       ((OsEE_AccessMask)0x00000002UL)
#define OSEE_ACCESS_EXEC        ((OsEE_AccessMask)0x00000004UL)
#define OSEE_ACCESS_STACK       ((OsEE_AccessMask)0x00000008UL)
#define OSEE_ACCESS_GLOBAL      ((OsEE_AccessMask)0x80000000UL)
#define OSEE_ACCESS_TYPE_NUM    4U

typedef enum OsEE_AccessType_tag {
    OSEE_ACCESS_TYPE_READ = 0,
    OSEE_ACCESS_TYPE_WRITE,
    OSEE_ACCESS_TYPE_EXEC,
    OSEE_ACCESS_TYPE_STACK
} OsEE_AccessType;

typedef OsEE_AccessMask AccessType;
typedef uint8_t RestartType;
#define OSEE_NO_RESTART         ((RestartType)0U)
#define OSEE_RESTART            ((RestartType)1U)
#ifndef NO_RESTART
#define NO_RESTART              OSEE_NO_RESTART
#endif
#ifndef RESTART
#define RESTART                 OSEE_RESTART
#endif

/** @brief Trusted application classification. */
typedef enum OsEE_AppTrustType_tag {
    APP_UNTRUSTED = 0U,
    APP_TRUSTED   = 1U
} OsEE_AppTrustType;

/** @brief OS-Application lifecycle states. */
typedef enum OsEE_AppState_tag {
    APP_STATE_UNINIT = 0,
    APP_STATE_ACCESSIBLE,
    APP_STATE_RESTARTING,
    APP_STATE_TERMINATED
} OsEE_AppStateType;

typedef OsEE_AppStateType OsEE_AppState;
typedef OsEE_AppStateType ApplicationStateType;

/* Legacy and AUTOSAR-style aliases. */
#define OSEE_APP_UNINIT         APP_STATE_UNINIT
#define OSEE_APP_TERMINATED     APP_STATE_TERMINATED
#define OSEE_APP_RESTARTING     APP_STATE_RESTARTING
#define OSEE_APP_ACCESSIBLE     APP_STATE_ACCESSIBLE
#define OSEE_APP_RUNNING        APP_STATE_ACCESSIBLE
#define APPLICATION_UNINITIALIZED APP_STATE_UNINIT
#define APPLICATION_ACCESSIBLE  APP_STATE_ACCESSIBLE
#define APPLICATION_RESTARTING  APP_STATE_RESTARTING
#define APPLICATION_TERMINATED  APP_STATE_TERMINATED

typedef TaskPrio OsEE_prio;

/** @brief Per-application runtime control block. */
typedef struct OsEE_AppCB_tag {
    union {
        OsEE_AppStateType   app_state;
        OsEE_AppStateType   state;
    };
    uint8_t                     trusted_func_calls_counter;
    boolean                     is_tp_delayed;
    uint32_t                    activate_cnt;
    const struct OsEE_AppDB_tag *p_app_db;
    uint8_t                     isr2_disable_nesting;
    boolean                     restart_task_active;
} OsEE_AppCB;

/** @brief Per-application constant descriptor block. */
typedef struct OsEE_AppDB_tag {
    uint8_t                     app_id;
    boolean                     is_trusted;
    boolean                     is_memory_protected;
    uint8_t                     app_asil;
    CoreIdType                  core_id;
    OsEE_prio                   app_prio;
    /* Legacy application capability mask (READ/WRITE/EXEC/GLOBAL). */
    OsEE_AccessMask             access_mask;

    /* Allowed address ranges (end is exclusive). */
    OsEE_addr                   code_start;
    OsEE_addr                   code_end;
    OsEE_addr                   data_start;
    OsEE_addr                   data_end;
    OsEE_addr                   periph_start;
    OsEE_addr                   periph_end;

    /* Tasks and ISR2 owned by this application. */
    uint8_t                     task_num;
    const TaskType             *p_task_table;
    uint8_t                     isr2_num;
    const IsrType              *p_isr2_table;

    /* Optional restart task activated after TerminateApplication(RESTART). */
    TaskType                    restart_task;

    /* Application hooks (spec names plus legacy aliases). */
    union {
        void (*p_startup_hook)(void);
        void (*startup_hook)(void);
    };
    union {
        void (*p_shutdown_hook)(StatusType);
        void (*shutdown_hook)(StatusType);
    };
    union {
        void (*p_error_hook)(StatusType);
        void (*error_hook)(StatusType);
    };
} OSEE_CONST OsEE_AppDB;

/** @brief Runtime handle stored in CCB::p_curr_app. */
struct OsEE_App_tag {
    const OsEE_AppDB  *p_db;
    OsEE_AppCB        *p_cb;
    ApplicationType    app_id;
};

typedef struct OsEE_App_tag OsEE_App;

/** @brief Trusted function index/parameter types. */
typedef uint8_t TrustedFunctionIndexType;
#define INVALID_TRUSTED_FUNCTION    ((TrustedFunctionIndexType)-1U)

typedef union OsEE_TrustedFunctionParameter_tag {
    P2VAR(void, TYPEDEF, OS_APPL_DATA)  p_param;
    VAR(uint32_t, TYPEDEF)              num_param;
} OsEE_TrustedFunctionParameter;

typedef P2VAR(OsEE_TrustedFunctionParameter, TYPEDEF, OS_APPL_DATA)
  TrustedFunctionParameterRefType;
typedef OsEE_TrustedFunctionParameter TrustedFunctionParameter;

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
#define PRO_RESTART                 OSEE_PROTECTION_RESTART_APPLICATION
#endif
#ifndef PRO_SHUTDOWN
#define PRO_SHUTDOWN                OSEE_PROTECTION_SHUTDOWN
#endif
#ifndef PRO_SHUTDOWN_ALL_CORES
#define PRO_SHUTDOWN_ALL_CORES      OSEE_PROTECTION_SHUTDOWN_ALL_CORES
#endif

/** @brief ProtectionHook callback type. */
typedef ProtectionHookReturnType (*OsEE_ProtectionHookType)(StatusType error);
/** @brief Application-level error hook callback type. */
typedef void (*OsEE_ApplicationHookType)(ApplicationType app, StatusType error);
/** @brief User hook callback type. */
typedef void (*OsEE_UserHookType)(StatusType error);

/** @brief Object types used by ACL and service protection. */
typedef enum OsEE_ObjectType_tag {
    OSEE_OBJECT_TASK = 0,
    OSEE_OBJECT_ISR,
    OSEE_OBJECT_RESOURCE,
    OSEE_OBJECT_COUNTER,
    OSEE_OBJECT_ALARM,
    OSEE_OBJECT_SCHEDULE_TABLE,
    OSEE_OBJECT_STACK,
    OSEE_OBJECT_PERIPHERAL,
    OSEE_OBJECT_MEMORY
} OsEE_ObjectType;

typedef OsEE_ObjectType ObjectType;

#ifndef OBJECT_TASK
#define OBJECT_TASK                 OSEE_OBJECT_TASK
#define OBJECT_ISR                  OSEE_OBJECT_ISR
#define OBJECT_RESOURCE             OSEE_OBJECT_RESOURCE
#define OBJECT_COUNTER              OSEE_OBJECT_COUNTER
#define OBJECT_ALARM                OSEE_OBJECT_ALARM
#define OBJECT_SCHEDULE_TABLE       OSEE_OBJECT_SCHEDULE_TABLE
#define OBJECT_STACK                OSEE_OBJECT_STACK
#define OBJECT_PERIPHERAL           OSEE_OBJECT_PERIPHERAL
#define OBJECT_MEMORY               OSEE_OBJECT_MEMORY
#endif

/** @brief Per-object ACL entry: one application bitmap per access type. */
typedef struct OsEE_ObjectAccess_tag {
    OsEE_ObjectType  object_type;
    uint16_t         object_index;
    ApplicationType  owner_app_id;
    uint32_t         access_mask[OSEE_ACCESS_TYPE_NUM];
} OsEE_ObjectAccessType;

/* Well-known global object ID ranges for the standard ObjectIDType API. */
#define OSEE_OBJECT_ID_TASK(id)             ((ObjectIDType)(id))
#define OSEE_OBJECT_ID_ISR(id)              ((ObjectIDType)(id))
#define OSEE_OBJECT_ID_RESOURCE(id)         ((ObjectIDType)(0x1000UL + (id)))
#define OSEE_OBJECT_ID_COUNTER(id)          ((ObjectIDType)(0x2000UL + (id)))
#define OSEE_OBJECT_ID_ALARM(id)            ((ObjectIDType)(0x3000UL + (id)))
#define OSEE_OBJECT_ID_SCHEDULE_TABLE(id)   ((ObjectIDType)(0x4000UL + (id)))
#define OSEE_OBJECT_ID_PERIPHERAL(id)       ((ObjectIDType)(0x5000UL + (id)))
#define OSEE_OBJECT_ID_MEMORY(id)           ((ObjectIDType)(0x6000UL + (id)))

/** @brief Exported static descriptors/control blocks. */
extern const OsEE_AppDB osEE_app_db[OS_APP_MAX_NUM];
extern OsEE_AppCB osEE_app_cb[OS_APP_MAX_NUM];

/** @brief Initialize application states, hooks and ACL state. */
void osEE_protection_init(void);

/** @brief Register a static application descriptor at runtime (tests/porting). */
StatusType osEE_app_register(ApplicationType app_id,
                             const OsEE_AppDB *p_app_db);
const OsEE_AppDB *osEE_app_get_db(ApplicationType app_id);
OsEE_AppCB *osEE_app_get_cb(ApplicationType app_id);

/** @brief Execute configured application startup hooks (once). */
void osEE_app_startup_all(void);

/** @brief Terminate all OS-Applications during shutdown. */
void osEE_app_shutdown_all(StatusType error);

/** @brief Multi-argument protection error entry point. */
StatusType osEE_ar_call_protection_error(StatusType error,
                                         uint32_t param1,
                                         uint32_t param2);

/** @brief Last protection error diagnostics (for hooks/DFX/tests). */
StatusType osEE_get_last_protection_error(void);
uint32_t osEE_get_last_protection_param1(void);
uint32_t osEE_get_last_protection_param2(void);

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

/** @brief Memory-protection runtime hooks (weak defaults). */
void osEE_hal_mp_run_task_func(P2FUNC(void, TYPEDEF, f)(void));
void osEE_hal_mp_setup_app_ranges(ApplicationType app_id, OsEE_bool enable);
OsEE_bool osEE_hal_mp_check_access(ApplicationType app_id,
                                   OsEE_addr address, MemSize size,
                                   OsEE_AccessMask access);
void osEE_hal_mp_disable_app_isr2(ApplicationType app_id, OsEE_bool disable);
void osEE_hal_mp_app_terminated(ApplicationType app_id);

/** @brief Object/application access checks and lifecycle. */
OsEE_bool osEE_check_app_object_access(ApplicationType app_id,
                                       OsEE_AccessMask mask);
ApplicationType osEE_get_current_application_id(void);
ApplicationType osEE_get_current_app_id(void);
void osEE_set_current_application(ApplicationType app_id);
OsEE_AppState osEE_get_application_state(ApplicationType app_id);
ApplicationStateType GetApplicationState(ApplicationType app_id);
StatusType osEE_terminate_application(ApplicationType app_id);
StatusType osEE_allow_access(ApplicationType app_id);

/** @brief Lifecycle helpers exposed for configuration and testing. */
StatusType osEE_app_terminate(ApplicationType app_id);
StatusType osEE_app_restart(ApplicationType app_id);
StatusType osEE_app_create_restart_task(ApplicationType app_id);
void osEE_app_terminate_all_tasks(ApplicationType app_id);
void osEE_app_disable_all_isr2(ApplicationType app_id);
void osEE_app_cleanup_timers(ApplicationType app_id);

/** @brief ACL object registry. */
void osEE_acl_reset(void);
StatusType osEE_acl_register_object(ObjectIDType object_id,
                                    const OsEE_ObjectAccessType *p_access);
StatusType osEE_acl_set_object_access(ObjectIDType object_id,
                                      AccessType access,
                                      uint32_t app_mask);
StatusType osEE_acl_set_object_owner(ObjectIDType object_id,
                                     ApplicationType owner_app_id);
const OsEE_ObjectAccessType *osEE_acl_get_object(ObjectIDType object_id);
OsEE_bool osEE_check_object_access(ApplicationType app_id,
                                   ObjectIDType object_id,
                                   AccessType access);
OsEE_bool osEE_check_object_ownership(ApplicationType app_id,
                                      ObjectIDType object_id);

/** @brief Priority cap and restoration used by trusted functions. */
void osEE_scheduler_set_prio_cap(TaskPrio app_prio);
void osEE_scheduler_restore_prio_cap(void);
void osEE_scheduler_reset_prio_cap(void);

#if defined(OSEE_HAS_SCHEDULE_TABLES)
#include "ee_oo_schedule_table.h"
/** @brief Schedule-table ownership used by application termination cleanup. */
void osEE_acl_register_schedule_owner(ApplicationType app_id,
                                      ScheduleTableType table_id);
#endif /* OSEE_HAS_SCHEDULE_TABLES */

#if defined(OSEE_HAS_TRUSTED_FUNCTION)
/** @brief Trusted function API. */
typedef struct OsEE_TrustedFunctionType_tag {
    union {
        ApplicationType owner;
        ApplicationType target_app_id;
    };
    uint32_t func_id;
    union {
        P2FUNC(void, OS_APPL_CODE, func)(TrustedFunctionParameterRefType);
        P2FUNC(void, OS_APPL_CODE, p_func)(TrustedFunctionParameterRefType);
    };
    OsEE_bool used;
    OsEE_bool param_check;
} OsEE_TrustedFunctionType;

#ifndef OSEE_TRUSTED_FUNCTION_NUMBER
#define OSEE_TRUSTED_FUNCTION_NUMBER    8U
#endif
#ifndef OSEE_TRUSTED_FUNCTION_MAX_NESTING
#define OSEE_TRUSTED_FUNCTION_MAX_NESTING 8U
#endif

StatusType osEE_trusted_function_register(TrustedFunctionIndexType index,
                                          ApplicationType owner,
                                          P2FUNC(void, OS_APPL_CODE, func)
                                            (TrustedFunctionParameterRefType));
StatusType osEE_trusted_function_register_ex(TrustedFunctionIndexType index,
                                             ApplicationType target_app,
                                             uint32_t func_id,
                                             P2FUNC(void, OS_APPL_CODE, func)
                                               (TrustedFunctionParameterRefType),
                                             OsEE_bool param_check);
StatusType osEE_call_trusted_function(TrustedFunctionIndexType index,
                                      OsEE_TrustedFunctionParameter param);
const OsEE_TrustedFunctionType *osEE_trusted_function_get(
    TrustedFunctionIndexType index);
#endif /* OSEE_HAS_TRUSTED_FUNCTION */

/** @brief Service protection types. */
typedef OsEE_addr           MemoryStartAddressType;
typedef MemSize             MemorySizeType;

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
#if defined(OSEE_HAS_TRUSTED_FUNCTION)
FUNC(StatusType, OS_CODE) CallTrustedFunction(TrustedFunctionIndexType FunctionIndex,
                                              TrustedFunctionParameterRefType FunctionParams);
#endif /* OSEE_HAS_TRUSTED_FUNCTION */

/** @brief Extended ACL check with explicit object type/index. */
OsEE_bool osEE_check_object_access_by_type(OsEE_ObjectType type,
                                           uint16_t object_index,
                                           ApplicationType app_id,
                                           AccessType access);

/** @brief Peripheral access channel (memory protected builds). */
uint8_t  osEE_read_peripheral8(OsEE_addr addr);
uint16_t osEE_read_peripheral16(OsEE_addr addr);
uint32_t osEE_read_peripheral32(OsEE_addr addr);
void   osEE_write_peripheral8(OsEE_addr addr, uint8_t value);
void   osEE_write_peripheral16(OsEE_addr addr, uint16_t value);
void   osEE_write_peripheral32(OsEE_addr addr, uint32_t value);
void   osEE_modify_peripheral8(OsEE_addr addr, uint8_t mask, uint8_t value);
void   osEE_modify_peripheral16(OsEE_addr addr, uint16_t mask, uint16_t value);
void   osEE_modify_peripheral32(OsEE_addr addr, uint32_t mask, uint32_t value);

#if (defined(OSEE_HAS_PERIPHERAL_PROTECTION))
FUNC(uint8_t, OS_CODE) ReadPeripheral8(VAR(uintptr_t, AUTOMATIC) addr);
FUNC(uint16_t, OS_CODE) ReadPeripheral16(VAR(uintptr_t, AUTOMATIC) addr);
FUNC(uint32_t, OS_CODE) ReadPeripheral32(VAR(uintptr_t, AUTOMATIC) addr);
FUNC(void, OS_CODE) WritePeripheral8(VAR(uintptr_t, AUTOMATIC) addr,
                                     VAR(uint8_t, AUTOMATIC) value);
FUNC(void, OS_CODE) WritePeripheral16(VAR(uintptr_t, AUTOMATIC) addr,
                                      VAR(uint16_t, AUTOMATIC) value);
FUNC(void, OS_CODE) WritePeripheral32(VAR(uintptr_t, AUTOMATIC) addr,
                                      VAR(uint32_t, AUTOMATIC) value);
FUNC(void, OS_CODE) ModifyPeripheral8(VAR(uintptr_t, AUTOMATIC) addr,
                                      VAR(uint8_t, AUTOMATIC) mask,
                                      VAR(uint8_t, AUTOMATIC) value);
FUNC(void, OS_CODE) ModifyPeripheral16(VAR(uintptr_t, AUTOMATIC) addr,
                                       VAR(uint16_t, AUTOMATIC) mask,
                                       VAR(uint16_t, AUTOMATIC) value);
FUNC(void, OS_CODE) ModifyPeripheral32(VAR(uintptr_t, AUTOMATIC) addr,
                                       VAR(uint32_t, AUTOMATIC) mask,
                                       VAR(uint32_t, AUTOMATIC) value);
#endif /* OSEE_HAS_PERIPHERAL_PROTECTION */

#if (defined(OSEE_HAS_MMU))
Std_ReturnType osEE_mmu_map(uint32_t virt_addr, uint32_t phys_addr,
                            uint32_t size, uint32_t attr);
Std_ReturnType osEE_mmu_update_attr(uint32_t virt_addr, uint32_t attr);
Std_ReturnType osEE_mmu_unmap(uint32_t virt_addr, uint32_t size);
int32_t osEE_mmu_init(void *pool, uint32_t pool_bytes);
#endif /* OSEE_HAS_MMU */

#if (defined(OSEE_HAS_SMMU))
Std_ReturnType osEE_smmu_map(uint8_t sid, uint32_t iova, uint32_t phys_addr,
                             uint32_t size, uint32_t attr);
Std_ReturnType osEE_smmu_unmap(uint8_t sid, uint32_t iova, uint32_t size);
int32_t osEE_smmu_init(uintptr_t base, void *pool, uint32_t pool_bytes);
#endif /* OSEE_HAS_SMMU */

#endif /* OSEE_HAS_PROTECTION_API */

#endif /* OSEE_OO_PROTECTION_H */
