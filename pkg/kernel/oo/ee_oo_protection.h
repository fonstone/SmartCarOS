/**
 * @file    ee_oo_protection.h
 * @brief   SmartCarOs OS-Application 保护与服务保护（Phase H）。
 *
 * 四层纵深：ACL 位图 → 内存区域 → 栈监控 → ProtectionHook。
 * 以 OSEE_HAS_MEMORY_PROTECTION / OSEE_HAS_SERVICE_PROTECTION 门控。
 */

#ifndef OSEE_OO_PROTECTION_H
#define OSEE_OO_PROTECTION_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))

#ifndef OSEE_APPLICATION_TYPE
#define OSEE_APPLICATION_TYPE   VAR(unsigned char, TYPEDEF)
#endif
typedef OSEE_APPLICATION_TYPE   ApplicationType;

#ifndef OS_APPL_CODE
#define OS_APPL_CODE
#endif
#define INVALID_APPLICATION     ((ApplicationType)-1)

/** @brief 访问类型位。 */
typedef OsEE_reg OsEE_AccessMask;
#define OSEE_ACCESS_NONE        ((OsEE_AccessMask)0x00000000UL)
#define OSEE_ACCESS_READ        ((OsEE_AccessMask)0x00000001UL)
#define OSEE_ACCESS_WRITE       ((OsEE_AccessMask)0x00000002UL)
#define OSEE_ACCESS_EXEC        ((OsEE_AccessMask)0x00000004UL)
#define OSEE_ACCESS_STACK       ((OsEE_AccessMask)0x00000008UL)
#define OSEE_ACCESS_GLOBAL      ((OsEE_AccessMask)0x80000000UL)

/** @brief OS-Application 状态。 */
typedef enum OsEE_AppState_tag {
    OSEE_APP_TERMINATED = 0,
    OSEE_APP_RUNNING,
    OSEE_APP_RESTARTING,
    OSEE_APP_ACCESSIBLE
} OsEE_AppState;

/** @brief 每应用运行期控制块。 */
typedef struct OsEE_AppCB_tag {
    VAR(OsEE_AppState, TYPEDEF)     state;
    VAR(OsEE_reg, TYPEDEF)          trusted_func_calls_counter;
    VAR(OsEE_bool, TYPEDEF)         is_tp_delayed;
} OsEE_AppCB;

/** @brief 每应用常量描述块。 */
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

/** @brief 可信函数索引。 */
typedef uint8_t TrustedFunctionIndexType;
#define INVALID_TRUSTED_FUNCTION    ((TrustedFunctionIndexType)-1)

/** @brief 可信函数参数（指针或数值）。 */
typedef union OsEE_TrustedFunctionParameter_tag {
    P2VAR(void, TYPEDEF, OS_APPL_DATA)  p_param;
    VAR(uint32_t, TYPEDEF)              num_param;
} OsEE_TrustedFunctionParameter;

/** @brief 保护错误策略。 */
typedef enum OsEE_ProtectionReturnType_tag {
    OSEE_PROTECTION_IGNORE = 0,
    OSEE_PROTECTION_TERMINATE_TASK,
    OSEE_PROTECTION_TERMINATE_APPLICATION,
    OSEE_PROTECTION_RESTART_APPLICATION,
    OSEE_PROTECTION_SHUTDOWN,
    OSEE_PROTECTION_SHUTDOWN_ALL_CORES
} OsEE_ProtectionReturnType;

/** @brief 初始化应用状态表。 */
void osEE_protection_init(void);

/** @brief 关机时终止全部 OS-Application 并调用其关机钩子。 */
void osEE_app_shutdown_all(StatusType error);

/** @brief 保护错误统一入口。 */
StatusType osEE_ar_call_protection_error(StatusType error);

/** @brief 在内存保护下运行任务函数（弱默认实现直接调用）。 */
void osEE_hal_mp_run_task_func(P2FUNC(void, TYPEDEF, f)(void));

/** @brief 校验当前上下文对对象的访问权限。 */
OsEE_bool osEE_check_app_object_access(ApplicationType app_id,
                                       OsEE_AccessMask mask);

/** @brief 读取当前应用 ID。 */
ApplicationType osEE_get_current_application_id(void);

/** @brief 终止指定应用。 */
StatusType osEE_terminate_application(ApplicationType app_id);

/** @brief 允许访问（RESTARTING → ACCESSIBLE）。 */
StatusType osEE_allow_access(ApplicationType app_id);

/** @brief 调用可信函数。 */
StatusType osEE_call_trusted_function(TrustedFunctionIndexType index,
                                      OsEE_TrustedFunctionParameter param);

/** @brief 服务保护类型。 */
typedef OsEE_AccessMask     AccessType;
typedef uint8_t             RestartType;
#define OSEE_NO_RESTART     ((RestartType)0U)
#define OSEE_RESTART        ((RestartType)1U)
typedef OsEE_addr           MemoryStartAddressType;
typedef MemSize             MemorySizeType;
typedef P2VAR(OsEE_TrustedFunctionParameter, TYPEDEF, OS_APPL_DATA)
  TrustedFunctionParameterRefType;

/** @brief 可信函数描述。 */
typedef struct OsEE_TrustedFunctionType_tag {
    ApplicationType owner;
    P2FUNC(void, OS_APPL_CODE, func)(TrustedFunctionParameterRefType);
    OsEE_bool used;
} OsEE_TrustedFunctionType;

#ifndef OSEE_TRUSTED_FUNCTION_NUMBER
#define OSEE_TRUSTED_FUNCTION_NUMBER    8U
#endif

/** @brief 注册可信函数。 */
StatusType osEE_trusted_function_register(TrustedFunctionIndexType index,
                                          ApplicationType owner,
                                          P2FUNC(void, OS_APPL_CODE, func)
                                            (TrustedFunctionParameterRefType));

/* AUTOSAR 服务保护公开 API。 */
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

/* 内存保护下唯一合法的外设访问通道。 */
uint8_t  osEE_read_peripheral8(OsEE_addr addr);
uint16_t osEE_read_peripheral16(OsEE_addr addr);
uint32_t osEE_read_peripheral32(OsEE_addr addr);
void   osEE_write_peripheral8(OsEE_addr addr, uint8_t value);
void   osEE_write_peripheral16(OsEE_addr addr, uint16_t value);
void   osEE_write_peripheral32(OsEE_addr addr, uint32_t value);
void   osEE_modify_peripheral32(OsEE_addr addr, uint32_t mask, uint32_t value);

#endif /* OSEE_HAS_MEMORY_PROTECTION || OSEE_HAS_SERVICE_PROTECTION */

#endif /* OSEE_OO_PROTECTION_H */
