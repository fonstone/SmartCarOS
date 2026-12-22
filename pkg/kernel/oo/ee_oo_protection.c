/**
 * @file    ee_oo_protection.c
 * @brief   Application ACL, unified protection error entry, trusted functions
 *          and peripheral access implementation.
 */

#include "ee_internal.h"
#include "ee_oo_protection.h"

#undef osEE_ar_call_protection_error

#if (defined(OSEE_HAS_BSW_HOOKS))
extern uint8_t Scm_IsInitialized(void);
extern uint8_t Scm_ReportProtectionError(uint32_t errorCode,
                                         uint32_t errorParam);
#endif /* OSEE_HAS_BSW_HOOKS */

#if (defined(OSEE_HAS_PROTECTION_API))

#ifndef OSEE_APPLICATION_NUMBER
#define OSEE_APPLICATION_NUMBER     8U
#endif

#ifndef OSEE_PERIPHERAL_RANGE_NUMBER
#define OSEE_PERIPHERAL_RANGE_NUMBER 8U
#endif

typedef struct OsEE_PeripheralRange_tag {
    OsEE_addr      base;
    OsEE_addr      end;
    OsEE_AccessMask access_mask;
} OSEE_CONST OsEE_PeripheralRange;

static OSEE_CONST OsEE_AppDB osEE_app_db[OSEE_APPLICATION_NUMBER] = {
    { OSEE_ACCESS_GLOBAL, OSEE_TRUE,  OSEE_FALSE, 0U, 0U, NULL, NULL, NULL },
    { OSEE_ACCESS_READ | OSEE_ACCESS_WRITE, OSEE_FALSE, OSEE_TRUE, 0U, 1U,
      NULL, NULL, NULL },
    { OSEE_ACCESS_READ, OSEE_FALSE, OSEE_TRUE, 0U, 2U, NULL, NULL, NULL },
    { OSEE_ACCESS_READ | OSEE_ACCESS_EXEC, OSEE_FALSE, OSEE_FALSE, 0U, 3U,
      NULL, NULL, NULL },
    { OSEE_ACCESS_NONE, OSEE_FALSE, OSEE_FALSE, 0U, 4U, NULL, NULL, NULL },
    { OSEE_ACCESS_NONE, OSEE_FALSE, OSEE_FALSE, 0U, 4U, NULL, NULL, NULL },
    { OSEE_ACCESS_NONE, OSEE_FALSE, OSEE_FALSE, 0U, 4U, NULL, NULL, NULL },
    { OSEE_ACCESS_NONE, OSEE_FALSE, OSEE_FALSE, 0U, 4U, NULL, NULL, NULL }
};

static OSEE_CONST OsEE_PeripheralRange
  osEE_peripheral_ranges[OSEE_PERIPHERAL_RANGE_NUMBER] = {
    { (OsEE_addr)0x00000000U, (OsEE_addr)0x00000000U, OSEE_ACCESS_NONE },
    { (OsEE_addr)0x00000000U, (OsEE_addr)0x00000000U, OSEE_ACCESS_NONE },
    { (OsEE_addr)0x00000000U, (OsEE_addr)0x00000000U, OSEE_ACCESS_NONE },
    { (OsEE_addr)0x00000000U, (OsEE_addr)0x00000000U, OSEE_ACCESS_NONE },
    { (OsEE_addr)0x00000000U, (OsEE_addr)0x00000000U, OSEE_ACCESS_NONE },
    { (OsEE_addr)0x00000000U, (OsEE_addr)0x00000000U, OSEE_ACCESS_NONE },
    { (OsEE_addr)0x00000000U, (OsEE_addr)0x00000000U, OSEE_ACCESS_NONE },
    { (OsEE_addr)0x00000000U, (OsEE_addr)0x00000000U, OSEE_ACCESS_NONE }
};

static OsEE_AppCB osEE_app_cb[OSEE_APPLICATION_NUMBER];
static OsEE_TrustedFunctionType osEE_trusted_funcs[OSEE_TRUSTED_FUNCTION_NUMBER];
static ApplicationType osEE_current_app = INVALID_APPLICATION;
static StatusType osEE_last_protection_error = E_OK;
static boolean osEE_in_protection_hook = FALSE;
static boolean osEE_in_user_hook = FALSE;
static OsEE_ProtectionHookType osEE_registered_protection_hook;
static OsEE_ApplicationHookType
  osEE_registered_app_hook[OSEE_APPLICATION_NUMBER];
static OsEE_UserHookType osEE_registered_user_hook;

#if defined(__GNUC__)
#define OSEE_PROT_WEAK  __attribute__((weak))
#else
#define OSEE_PROT_WEAK
#endif

OSEE_PROT_WEAK void osEE_hal_mp_setup_app_ranges(ApplicationType app_id,
                                                  OsEE_bool enable)
{
    (void)app_id;
    (void)enable;
}

#if defined(OSEE_HAS_ARTI)
#include "ee_oo_trace.h"
#endif

#if defined(OSEE_HAS_DFX)
#include "ee_std_dfx.h"
#endif

OSEE_PROT_WEAK ProtectionHookReturnType ProtectionHook(StatusType error)
{
    (void)error;
    return OSEE_PROTECTION_SHUTDOWN;
}

OSEE_PROT_WEAK void osEE_protection_hal_dem_report(StatusType error)
{
    (void)error;
}

OSEE_PROT_WEAK void osEE_protection_hal_dlt_report(StatusType error,
                                                   uint32_t param1,
                                                   uint32_t param2)
{
    (void)param2;
#if (defined(OSEE_HAS_BSW_HOOKS))
    if (Scm_IsInitialized() != 0U) {
        (void)Scm_ReportProtectionError((uint32_t)error, param1);
    }
#else
    (void)error;
    (void)param1;
#endif
}

OSEE_PROT_WEAK void osEE_hal_mp_run_task_func(P2FUNC(void, TYPEDEF, f)(void))
{
    if (f != NULL) {
        f();
    }
}

static void osEE_protection_terminate_current_task(void)
{
    OsEE_TDB *p_curr;

    if ((osEE_get_curr_core() == NULL) ||
        (osEE_get_curr_core()->p_ccb == NULL)) {
        return;
    }
    p_curr = osEE_get_curr_task();
    if ((p_curr == NULL) || (p_curr->p_tcb == NULL)) {
        return;
    }
    p_curr->p_tcb->current_num_of_act = 0U;
    p_curr->p_tcb->status = OSEE_TASK_SUSPENDED;
    p_curr->p_tcb->current_prio = p_curr->ready_prio;
}

static void osEE_protection_apply_policy(StatusType error,
                                         OsEE_ProtectionReturnType policy)
{
    ApplicationType app = osEE_current_app;

    switch (policy) {
    case OSEE_PROTECTION_IGNORE:
        break;
    case OSEE_PROTECTION_TERMINATE_TASK:
        osEE_protection_terminate_current_task();
        break;
    case OSEE_PROTECTION_TERMINATE_APPLICATION:
        if (app != INVALID_APPLICATION) {
            (void)osEE_terminate_application(app);
        }
        break;
    case OSEE_PROTECTION_RESTART_APPLICATION:
        if (app != INVALID_APPLICATION) {
            osEE_app_cb[app].state = OSEE_APP_RESTARTING;
        }
        break;
    case OSEE_PROTECTION_RESTART_SYSTEM:
        osEE_ForceShutdown(E_OS_RESTART);
        break;
    case OSEE_PROTECTION_SHUTDOWN:
    case OSEE_PROTECTION_SHUTDOWN_ALL_CORES:
    default:
        osEE_ForceShutdown(error);
        break;
    }
}

void osEE_protection_init(void)
{
    ApplicationType app;
    TrustedFunctionIndexType i;

    for (app = 0U; app < (ApplicationType)OSEE_APPLICATION_NUMBER; ++app) {
        osEE_app_cb[app].state = OSEE_APP_RUNNING;
        osEE_app_cb[app].trusted_func_calls_counter = 0UL;
        osEE_app_cb[app].is_tp_delayed = OSEE_FALSE;
        osEE_registered_app_hook[app] = NULL;
    }
    for (i = 0U; i < (TrustedFunctionIndexType)OSEE_TRUSTED_FUNCTION_NUMBER; ++i) {
        osEE_trusted_funcs[i].owner = INVALID_APPLICATION;
        osEE_trusted_funcs[i].func = NULL;
        osEE_trusted_funcs[i].used = OSEE_FALSE;
    }
    osEE_current_app = 0U;
    osEE_last_protection_error = E_OK;
    osEE_in_protection_hook = FALSE;
    osEE_in_user_hook = FALSE;
    osEE_registered_protection_hook = NULL;
    osEE_registered_user_hook = NULL;
}

void osEE_app_shutdown_all(StatusType error)
{
    ApplicationType app;

    (void)error;
    for (app = 0U; app < (ApplicationType)OSEE_APPLICATION_NUMBER; ++app) {
        if (osEE_app_db[app].shutdown_hook != NULL) {
            osEE_app_db[app].shutdown_hook();
        }
        osEE_app_cb[app].state = OSEE_APP_TERMINATED;
        osEE_hal_mp_setup_app_ranges(app, OSEE_FALSE);
    }
}

void osEE_call_application_hook(ApplicationType app, StatusType error)
{
    if (app >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return;
    }
    if (osEE_registered_app_hook[app] != NULL) {
        osEE_registered_app_hook[app](app, error);
    } else if (osEE_app_db[app].error_hook != NULL) {
        osEE_app_db[app].error_hook();
    }
}

void osEE_call_user_hook(StatusType error)
{
    if ((osEE_registered_user_hook == NULL) ||
        (osEE_in_user_hook != FALSE)) {
        return;
    }
    osEE_in_user_hook = TRUE;
    osEE_registered_user_hook(error);
    osEE_in_user_hook = FALSE;
}

StatusType osEE_ar_call_protection_error(StatusType error,
                                         uint32_t param1,
                                         uint32_t param2)
{
    OsEE_ProtectionHookType hook;
    OsEE_ProtectionReturnType policy;
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
    OsEE_os_context prev_ctx = OSEE_KERNEL_CTX;

    if (osEE_in_protection_hook != FALSE) {
        osEE_ForceShutdown(E_OS_SYS_INTERNAL_DEADLOCK);
        return E_OS_SYS_INTERNAL_DEADLOCK;
    }

    osEE_in_protection_hook = TRUE;
    osEE_last_protection_error = error;
    if (p_ccb != NULL) {
        p_ccb->last_error = error;
#if (defined(OSEE_HAS_CONTEXT))
        prev_ctx = p_ccb->os_context;
        p_ccb->os_context = OSEE_PROTECTIONHOOK_CTX;
#endif
    }

#if defined(OSEE_HAS_DFX)
    Dfx_SaveErrorSnapshot((uint32_t)error, param1);
#endif
#if defined(OSEE_HAS_ARTI)
    osEE_arti_record_event(ARTI_EVENT_PROTECTION_ERROR, (uint16_t)error,
                           (uint16_t)param1, (uint16_t)param2);
#endif

    osEE_protection_hal_dem_report(error);
    osEE_protection_hal_dlt_report(error, param1, param2);
    osEE_call_application_hook(osEE_current_app, error);
    osEE_call_user_hook(error);

    hook = osEE_registered_protection_hook;
    if (hook != NULL) {
        policy = hook(error);
    } else {
        policy = ProtectionHook(error);
    }

    osEE_protection_apply_policy(error, policy);

    if (p_ccb != NULL) {
#if (defined(OSEE_HAS_CONTEXT))
        p_ccb->os_context = prev_ctx;
#endif
    }
    osEE_in_protection_hook = FALSE;
    return E_OK;
}

StatusType osEE_register_protection_hook(OsEE_ProtectionHookType hook)
{
    osEE_registered_protection_hook = hook;
    return E_OK;
}

StatusType osEE_register_application_hook(ApplicationType app,
                                          OsEE_ApplicationHookType hook)
{
    if (app >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return E_OS_ID;
    }
    osEE_registered_app_hook[app] = hook;
    return E_OK;
}

StatusType osEE_register_user_hook(OsEE_UserHookType hook)
{
    osEE_registered_user_hook = hook;
    return E_OK;
}

OsEE_bool osEE_check_app_object_access(ApplicationType app_id,
                                       OsEE_AccessMask mask)
{
    if (app_id >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return OSEE_FALSE;
    }
    if ((osEE_app_db[app_id].access_mask & OSEE_ACCESS_GLOBAL) != 0UL) {
        return OSEE_TRUE;
    }
    return ((osEE_app_db[app_id].access_mask & mask) == mask) ? OSEE_TRUE
                                                              : OSEE_FALSE;
}

ApplicationType osEE_get_current_application_id(void)
{
    return osEE_current_app;
}

OsEE_AppState osEE_get_application_state(ApplicationType app_id)
{
    if (app_id >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return OSEE_APP_TERMINATED;
    }
    return osEE_app_cb[app_id].state;
}

StatusType osEE_terminate_application(ApplicationType app_id)
{
    if (app_id >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return E_OS_ID;
    }

    if (osEE_app_db[app_id].shutdown_hook != NULL) {
        osEE_app_db[app_id].shutdown_hook();
    }
    osEE_app_cb[app_id].state = OSEE_APP_TERMINATED;
    osEE_hal_mp_setup_app_ranges(app_id, OSEE_FALSE);

    return E_OK;
}

StatusType osEE_allow_access(ApplicationType app_id)
{
    if (app_id >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return E_OS_ID;
    }
    if (osEE_app_cb[app_id].state != OSEE_APP_RESTARTING) {
        return E_OS_STATE;
    }

    osEE_app_cb[app_id].state = OSEE_APP_ACCESSIBLE;
    osEE_hal_mp_setup_app_ranges(app_id, OSEE_TRUE);
    return E_OK;
}

StatusType osEE_call_trusted_function(TrustedFunctionIndexType index,
                                      OsEE_TrustedFunctionParameter param)
{
    OsEE_TrustedFunctionType *entry;

    if (index >= (TrustedFunctionIndexType)OSEE_TRUSTED_FUNCTION_NUMBER) {
        return E_OS_ID;
    }

    entry = &osEE_trusted_funcs[index];
    if (entry->used == OSEE_FALSE) {
        return E_OS_ID;
    }
    if ((entry->owner != INVALID_APPLICATION) &&
        (entry->owner != osEE_current_app)) {
        return E_OS_ACCESS;
    }

    if (entry->func != NULL) {
        entry->func((TrustedFunctionParameterRefType)&param);
    }
    if (osEE_current_app < (ApplicationType)OSEE_APPLICATION_NUMBER) {
        ++osEE_app_cb[osEE_current_app].trusted_func_calls_counter;
    }
    return E_OK;
}

StatusType osEE_trusted_function_register(TrustedFunctionIndexType index,
                                          ApplicationType owner,
                                          P2FUNC(void, OS_APPL_CODE, func)
                                            (TrustedFunctionParameterRefType))
{
    if ((index >= (TrustedFunctionIndexType)OSEE_TRUSTED_FUNCTION_NUMBER) ||
        (func == NULL) ||
        ((owner != INVALID_APPLICATION) &&
         (owner >= (ApplicationType)OSEE_APPLICATION_NUMBER))) {
        return E_OS_ID;
    }

    osEE_trusted_funcs[index].owner = owner;
    osEE_trusted_funcs[index].func = func;
    osEE_trusted_funcs[index].used = OSEE_TRUE;
    return E_OK;
}

OSEE_PROT_WEAK OsEE_bool osEE_hal_mp_check_access(ApplicationType app_id,
                                                   OsEE_addr address,
                                                   MemSize size,
                                                   OsEE_AccessMask access)
{
    (void)app_id;
    (void)address;
    (void)size;
    (void)access;
    return OSEE_TRUE;
}

FUNC(StatusType, OS_CODE)
  CheckObjectAccess
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC)    Object,
  VAR(AccessType, AUTOMATIC)      Access
)
{
    (void)Object;

    if (Application >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return E_OS_ID;
    }
    return (osEE_check_app_object_access(Application, (OsEE_AccessMask)Access)
                == OSEE_TRUE)
               ? E_OK
               : E_OS_ACCESS;
}

FUNC(StatusType, OS_CODE)
  CheckObjectOwnership
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC)    Object
)
{
    OsEE_AccessMask ownerMask;

    if (Application >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return E_OS_ID;
    }

    ownerMask = (OsEE_AccessMask)Object;
    if ((osEE_app_db[Application].access_mask & OSEE_ACCESS_GLOBAL) != 0UL) {
        return E_OK;
    }
    if ((ownerMask & ((OsEE_AccessMask)1UL << Application)) != 0UL) {
        return E_OK;
    }
    return E_OS_ACCESS;
}

FUNC(StatusType, OS_CODE)
  CheckTaskMemoryAccess
(
  VAR(TaskType, AUTOMATIC)                 TaskID,
  VAR(MemoryStartAddressType, AUTOMATIC)   Address,
  VAR(MemorySizeType, AUTOMATIC)           Size,
  VAR(AccessType, AUTOMATIC)               Access
)
{
    ApplicationType app = GetApplicationID(TaskID);

    if (app >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return E_OS_ID;
    }
    return (osEE_hal_mp_check_access(app, (OsEE_addr)Address, Size,
                                     (OsEE_AccessMask)Access) == OSEE_TRUE)
               ? E_OK
               : E_OS_ACCESS;
}

FUNC(StatusType, OS_CODE)
  CheckISRMemoryAccess
(
  VAR(ISRType, AUTOMATIC)                  ISRID,
  VAR(MemoryStartAddressType, AUTOMATIC)   Address,
  VAR(MemorySizeType, AUTOMATIC)           Size,
  VAR(AccessType, AUTOMATIC)               Access
)
{
    ApplicationType app = GetApplicationID((TaskType)ISRID);

    if (app >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return E_OS_ID;
    }
    return (osEE_hal_mp_check_access(app, (OsEE_addr)Address, Size,
                                     (OsEE_AccessMask)Access) == OSEE_TRUE)
               ? E_OK
               : E_OS_ACCESS;
}

FUNC(ApplicationType, OS_CODE)
  GetApplicationID
(
  VAR(TaskType, AUTOMATIC) TaskID
)
{
    if (TaskID == (TaskType)-1) {
        return INVALID_APPLICATION;
    }
    return (ApplicationType)((OsEE_reg)TaskID %
                             (OsEE_reg)OSEE_APPLICATION_NUMBER);
}

FUNC(ApplicationType, OS_CODE)
  GetCurrentApplicationID
(
  void
)
{
    return osEE_current_app;
}

FUNC(StatusType, OS_CODE)
  TerminateApplication
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(RestartType, AUTOMATIC)     RestartOption
)
{
    StatusType ret;

    if (Application >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return E_OS_ID;
    }

    ret = osEE_terminate_application(Application);
    if ((ret == E_OK) && (RestartOption == OSEE_RESTART)) {
        osEE_app_cb[Application].state = OSEE_APP_RESTARTING;
    }
    return ret;
}

FUNC(StatusType, OS_CODE)
  AllowAccess
(
  void
)
{
    if (osEE_current_app >= (ApplicationType)OSEE_APPLICATION_NUMBER) {
        return E_OS_ID;
    }
    if (osEE_app_cb[osEE_current_app].state != OSEE_APP_RESTARTING) {
        return E_OS_STATE;
    }

    osEE_app_cb[osEE_current_app].state = OSEE_APP_ACCESSIBLE;
    osEE_hal_mp_setup_app_ranges(osEE_current_app, OSEE_TRUE);
    return E_OK;
}

FUNC(StatusType, OS_CODE)
  CallTrustedFunction
(
  VAR(TrustedFunctionIndexType, AUTOMATIC)        FunctionIndex,
  VAR(TrustedFunctionParameterRefType, AUTOMATIC) FunctionParams
)
{
    if (FunctionParams == NULL) {
        return E_OS_PARAM_POINTER;
    }
    return osEE_call_trusted_function(FunctionIndex, *FunctionParams);
}

static OsEE_bool osEE_peripheral_allowed(OsEE_addr addr, OsEE_AccessMask mask)
{
    OsEE_reg i;

    for (i = 0U; i < OSEE_PERIPHERAL_RANGE_NUMBER; ++i) {
        if ((addr >= osEE_peripheral_ranges[i].base) &&
            (addr < osEE_peripheral_ranges[i].end)) {
            if (osEE_current_app == INVALID_APPLICATION) {
                return OSEE_TRUE;
            }
            if ((osEE_peripheral_ranges[i].access_mask & mask) != 0UL) {
                return OSEE_TRUE;
            }
            (void)osEE_ar_call_protection_error(E_OS_PROTECTION_MEMORY,
                                                (uint32_t)(uintptr_t)addr, 0U);
            return OSEE_FALSE;
        }
    }

    return (osEE_current_app == INVALID_APPLICATION) ? OSEE_TRUE : OSEE_FALSE;
}

uint8_t osEE_read_peripheral8(OsEE_addr addr)
{
    if (osEE_peripheral_allowed(addr, OSEE_ACCESS_READ) == OSEE_FALSE) {
        return 0U;
    }
    return *(volatile unsigned char *)addr;
}

uint16_t osEE_read_peripheral16(OsEE_addr addr)
{
    if (osEE_peripheral_allowed(addr, OSEE_ACCESS_READ) == OSEE_FALSE) {
        return 0U;
    }
    return *(volatile unsigned short *)addr;
}

uint32_t osEE_read_peripheral32(OsEE_addr addr)
{
    if (osEE_peripheral_allowed(addr, OSEE_ACCESS_READ) == OSEE_FALSE) {
        return 0UL;
    }
    return *(volatile unsigned int *)addr;
}

void osEE_write_peripheral8(OsEE_addr addr, uint8_t value)
{
    if (osEE_peripheral_allowed(addr, OSEE_ACCESS_WRITE) == OSEE_TRUE) {
        *(volatile unsigned char *)addr = value;
    }
}

void osEE_write_peripheral16(OsEE_addr addr, uint16_t value)
{
    if (osEE_peripheral_allowed(addr, OSEE_ACCESS_WRITE) == OSEE_TRUE) {
        *(volatile unsigned short *)addr = value;
    }
}

void osEE_write_peripheral32(OsEE_addr addr, uint32_t value)
{
    if (osEE_peripheral_allowed(addr, OSEE_ACCESS_WRITE) == OSEE_TRUE) {
        *(volatile uint32_t *)addr = value;
    }
}

void osEE_modify_peripheral32(OsEE_addr addr, uint32_t mask, uint32_t value)
{
    if (osEE_peripheral_allowed(addr, OSEE_ACCESS_WRITE) == OSEE_TRUE) {
        volatile unsigned int *reg = (volatile unsigned int *)addr;
        unsigned int current = *reg;
        *reg = (current & ~mask) | (value & mask);
    }
}

#endif /* OSEE_HAS_PROTECTION_API */
