/**
 * @file    test_os_memory_protection.c
 * @brief   Host tests for OS-Application, ACL, trusted functions, peripheral
 *          protection, stack monitoring and MMU/SMMU/MPU/PMP drivers.
 */

#include <string.h>

#include "test_framework.h"
#include "ee_internal.h"
#include "ee_oo_protection.h"
#include "ee_std_stack_monitoring.h"
#include "Mm_Mmu.h"
#include "Mm_Smmu.h"
#include "Mm_Mpu.h"
#include "Mm_Pmp.h"

extern OsEE_KDB KDB;
extern OsEE_CDB CDB;
extern OsEE_KCB KCB;
extern OsEE_CCB CCB;

extern void osEE_hal_mp_setup_ranges(OsEE_CDB *p_cdb, OsEE_TDB *p_tdb);

#define MP_TASK_COUNT       6U
#define MP_TASK_IDLE        5U
#define MP_SN_COUNT         8U

static OsEE_TCB mp_tcbs[MP_TASK_COUNT];
static OsEE_TDB mp_tdbs[MP_TASK_COUNT];
static OsEE_TDB * const mp_tdb_ptrs[MP_TASK_COUNT] = {
    &mp_tdbs[0], &mp_tdbs[1], &mp_tdbs[2],
    &mp_tdbs[3], &mp_tdbs[4], &mp_tdbs[5]
};
static OsEE_SDB mp_sdbs[MP_TASK_COUNT];
static OsEE_SCB mp_scbs[MP_TASK_COUNT];
static OsEE_SN mp_sns[MP_SN_COUNT];

static OsEE_CounterCB mp_counter_cb;
static OsEE_CounterDB mp_counter_db;
static OsEE_CounterDB * const mp_counter_ptrs[1] = { &mp_counter_db };
#if defined(OSEE_HAS_ALARMS)
static OsEE_AlarmCB mp_alarm_cb;
static OsEE_AlarmDB mp_alarm_db;
static OsEE_AlarmDB * const mp_alarm_ptrs[1] = { &mp_alarm_db };
#endif

static OsEE_AppDB mp_app1_db;
static OsEE_AppDB mp_app2_db;
static OsEE_AppDB mp_app3_db;
static const TaskType mp_app1_tasks[2] = { 0U, 1U };
static const TaskType mp_app2_tasks[1] = { 2U };
static const IsrType mp_app2_isrs[1] = { 3U };

static ProtectionHookReturnType mp_policy;
static uint32_t mp_hook_calls;
static StatusType mp_hook_error;
static uint32_t mp_hook_param1;
static uint32_t mp_hook_param2;

static uint32_t mp_app1_shutdown_calls;
static StatusType mp_app1_shutdown_error;
static uint32_t mp_app2_shutdown_calls;
static StatusType mp_app2_shutdown_error;
static uint32_t mp_app1_startup_calls;

static uint32_t mp_tf_calls;
static uint32_t mp_tf_nested_calls;
static ApplicationType mp_tf_seen_app;
static TaskPrio mp_tf_seen_prio;
static uint8_t mp_tf_seen_counter;
static uint32_t mp_tf_seen_param;
static uint32_t mp_tf_nested_seen_counter;
static boolean mp_tf_run_nested;

static uint32_t mp_tf_inner_param;

/* Mock HAL tables for Mm_MpuSwitchApp / Mm_PmpSwitchApp. */
static int32_t mp_mpu_get_app_region(uint8_t appId, uint8_t index,
                                     uintptr_t *base, uint32_t *size,
                                     uint32_t *attributes)
{
    if ((appId != 9U) || (index != 0U)) {
        return -1;
    }
    *base = (uintptr_t)0x30000000U;
    *size = 0x10000U;
    *attributes = MM_MPU_ATTR_ENABLE | MM_MPU_ATTR_RW | MM_MPU_ATTR_NORMAL;
    return 0;
}

int32_t Mm_MpuHalGetAppRegion(uint8_t appId, uint8_t index, uintptr_t *base,
                              uint32_t *size, uint32_t *attributes)
{
    return mp_mpu_get_app_region(appId, index, base, size, attributes);
}

int32_t Mm_PmpHalGetAppRegion(uint8_t appId, uint8_t index, uintptr_t *base,
                              uint32_t *size, uint32_t *attributes)
{
    if ((appId != 9U) || (index != 0U)) {
        return -1;
    }
    *base = (uintptr_t)0x50000000U;
    *size = 0x20000U;
    *attributes = MM_PMP_ATTR_R | MM_PMP_ATTR_W | MM_PMP_ATTR_NAPOT;
    return 0;
}

static ProtectionHookReturnType mp_protection_hook(StatusType error)
{
    ++mp_hook_calls;
    mp_hook_error = error;
    return mp_policy;
}

static void mp_app1_shutdown(StatusType error)
{
    ++mp_app1_shutdown_calls;
    mp_app1_shutdown_error = error;
}

static void mp_app2_shutdown(StatusType error)
{
    ++mp_app2_shutdown_calls;
    mp_app2_shutdown_error = error;
}

static void mp_app1_startup(void)
{
    ++mp_app1_startup_calls;
}

static void mp_trusted_func(TrustedFunctionParameterRefType p_param)
{
    ++mp_tf_calls;
    mp_tf_seen_app = osEE_get_current_application_id();
    if ((CCB.p_curr != NULL) && (CCB.p_curr->p_tcb != NULL)) {
        mp_tf_seen_prio = CCB.p_curr->p_tcb->current_prio;
    }
    mp_tf_seen_counter = osEE_app_cb[2].trusted_func_calls_counter;
    mp_tf_seen_param = p_param->num_param;
    p_param->num_param = 0x5678U;
    if (mp_tf_run_nested != FALSE) {
        TrustedFunctionParameter nested_param;

        mp_tf_run_nested = FALSE;
        nested_param.p_param = &mp_tf_inner_param;
        (void)CallTrustedFunction((TrustedFunctionIndexType)2U,
                                  &nested_param);
    }
}

static void mp_trusted_nested(TrustedFunctionParameterRefType p_param)
{
    ++mp_tf_nested_calls;
    mp_tf_nested_seen_counter = osEE_app_cb[2].trusted_func_calls_counter;
    mp_tf_seen_app = osEE_get_current_application_id();
    if ((CCB.p_curr != NULL) && (CCB.p_curr->p_tcb != NULL)) {
        mp_tf_seen_prio = CCB.p_curr->p_tcb->current_prio;
    }
    (void)p_param;
}

static void mp_fill_app(OsEE_AppDB *p_db, uint8_t app_id, boolean trusted,
                        OsEE_AccessMask access)
{
    (void)memset(p_db, 0, sizeof(*p_db));
    p_db->app_id = app_id;
    p_db->is_trusted = trusted;
    p_db->is_memory_protected = OSEE_TRUE;
    p_db->app_asil = 1U;
    p_db->core_id = (CoreIdType)0U;
    p_db->app_prio = 0U;
    p_db->access_mask = access;
    p_db->restart_task = INVALID_TASK;
}

static void mp_prepare(void)
{
    MemSize i;

    (void)memset(&KDB, 0, sizeof(KDB));
    (void)memset(&CDB, 0, sizeof(CDB));
    (void)memset(&KCB, 0, sizeof(KCB));
    (void)memset(&CCB, 0, sizeof(CCB));
    (void)memset(mp_tcbs, 0, sizeof(mp_tcbs));
    (void)memset(mp_tdbs, 0, sizeof(mp_tdbs));
    (void)memset(mp_sdbs, 0, sizeof(mp_sdbs));
    (void)memset(mp_scbs, 0, sizeof(mp_scbs));
    (void)memset(mp_sns, 0, sizeof(mp_sns));
    (void)memset(&mp_counter_cb, 0, sizeof(mp_counter_cb));
    (void)memset(&mp_counter_db, 0, sizeof(mp_counter_db));
#if defined(OSEE_HAS_ALARMS)
    (void)memset(&mp_alarm_cb, 0, sizeof(mp_alarm_cb));
    (void)memset(&mp_alarm_db, 0, sizeof(mp_alarm_db));
#endif
    mp_fill_app(&mp_app1_db, 1U, OSEE_FALSE,
                OSEE_ACCESS_READ | OSEE_ACCESS_WRITE);
    mp_fill_app(&mp_app2_db, 2U, OSEE_FALSE, OSEE_ACCESS_READ);
    mp_fill_app(&mp_app3_db, 3U, OSEE_TRUE,
                OSEE_ACCESS_READ | OSEE_ACCESS_WRITE);
    mp_app1_db.data_start = (OsEE_addr)(uintptr_t)0x20000000U;
    mp_app1_db.data_end = (OsEE_addr)(uintptr_t)0x20010000U;
    mp_app1_db.code_start = (OsEE_addr)(uintptr_t)0x10000000U;
    mp_app1_db.code_end = (OsEE_addr)(uintptr_t)0x10010000U;
    mp_app1_db.task_num = 2U;
    mp_app1_db.p_task_table = mp_app1_tasks;
    mp_app1_db.p_shutdown_hook = mp_app1_shutdown;
    mp_app2_db.code_start = (OsEE_addr)(uintptr_t)0x30000000U;
    mp_app2_db.code_end = (OsEE_addr)(uintptr_t)0x30010000U;
    mp_app2_db.data_start = (OsEE_addr)(uintptr_t)0x40000000U;
    mp_app2_db.data_end = (OsEE_addr)(uintptr_t)0x40010000U;
    mp_app2_db.task_num = 1U;
    mp_app2_db.p_task_table = mp_app2_tasks;
    mp_app2_db.isr2_num = 1U;
    mp_app2_db.p_isr2_table = mp_app2_isrs;
    mp_app2_db.p_shutdown_hook = mp_app2_shutdown;
    mp_app3_db.core_id = (CoreIdType)1U;

    for (i = 0U; i < MP_TASK_COUNT; ++i) {
        mp_tdbs[i].p_tcb = &mp_tcbs[i];
        mp_tdbs[i].tid = (TaskType)i;
        mp_tdbs[i].ready_prio = (TaskPrio)(i + 1U);
        mp_tdbs[i].dispatch_prio = (TaskPrio)(i + 1U);
        mp_tdbs[i].max_num_of_act = 2U;
        mp_tdbs[i].task_type = (i == MP_TASK_IDLE)
                                   ? OSEE_TASK_TYPE_IDLE
                                   : OSEE_TASK_TYPE_BASIC;
        mp_tdbs[i].hdb.p_sdb = &mp_sdbs[i];
        mp_tdbs[i].hdb.p_scb = &mp_scbs[i];
        mp_tdbs[i].app_id = (uint8_t)((i < 2U) ? 1U : 2U);
    }
    mp_tdbs[2].task_type = OSEE_TASK_TYPE_BASIC;
    mp_tdbs[3].task_type = OSEE_TASK_TYPE_ISR2;
    mp_tdbs[MP_TASK_IDLE].task_type = OSEE_TASK_TYPE_IDLE;
    mp_tdbs[MP_TASK_IDLE].ready_prio = PRIO_IDLE;
    mp_tdbs[MP_TASK_IDLE].dispatch_prio = PRIO_IDLE;
    mp_tdbs[MP_TASK_IDLE].max_num_of_act = 1U;
    mp_tdbs[MP_TASK_IDLE].app_id = 0U;
    mp_tdbs[0].ready_prio = 10U;
    mp_tdbs[0].dispatch_prio = 10U;
    mp_tcbs[0].current_prio = 10U;

    mp_counter_db.p_counter_cb = &mp_counter_cb;
    mp_counter_db.info.maxallowedvalue = 1000U;
    mp_counter_db.info.ticksperbase = 1U;
    mp_counter_db.owner_app_id = 1U;
#if defined(OSEE_HAS_ALARMS)
    mp_alarm_db.super.p_trigger_cb = &mp_alarm_cb.super;
    mp_alarm_db.super.p_counter_db = &mp_counter_db;
    mp_alarm_db.super.type = OSEE_TRIGGER_ALARM;
    mp_alarm_db.super.id = 0U;
    mp_alarm_db.super.owner_app_id = 1U;
    mp_alarm_db.action.type = OSEE_ACTION_TASK;
    mp_alarm_db.action.param.p_tdb = &mp_tdbs[0];
#endif

    KDB.p_kcb = &KCB;
    KDB.p_tdb_ptr_array = &mp_tdb_ptrs;
    KDB.tdb_array_size = MP_TASK_COUNT;
    KDB.p_sn_array = &mp_sns;
    KDB.sn_array_size = MP_SN_COUNT;
    KDB.p_counter_ptr_array = &mp_counter_ptrs;
    KDB.counter_array_size = 1U;
#if defined(OSEE_HAS_ALARMS)
    KDB.p_alarm_ptr_array = &mp_alarm_ptrs;
    KDB.alarm_array_size = 1U;
#endif
    CDB.p_ccb = &CCB;
    CDB.p_idle_task = &mp_tdbs[MP_TASK_IDLE];

    osEE_kernel_data_init();
    osEE_protection_init();
    CCB.p_curr = &mp_tdbs[0];
    CCB.os_context = OSEE_TASK_CTX;
    mp_policy = OSEE_PROTECTION_IGNORE;
    mp_hook_calls = 0U;
    mp_hook_error = E_OK;
    mp_hook_param1 = 0U;
    mp_hook_param2 = 0U;
    mp_app1_shutdown_calls = 0U;
    mp_app2_shutdown_calls = 0U;
    mp_app1_startup_calls = 0U;
    (void)osEE_register_protection_hook(mp_protection_hook);
}

static void mp_register_apps(void)
{
    TEST_ASSERT_EQ(E_OK, osEE_app_register(1U, &mp_app1_db));
    TEST_ASSERT_EQ(E_OK, osEE_app_register(2U, &mp_app2_db));
    TEST_ASSERT_EQ(E_OK, osEE_app_register(3U, &mp_app3_db));
}

/*==============================================================================
 * H1: OS-Application model, ACL and service protection
 *============================================================================*/

static void test_mp_app_acl_and_service_api(void)
{
    OsEE_ObjectAccessType acl;

    TEST_BEGIN("MP H1: app model, ACL, ownership and memory access checks");
    mp_prepare();
    mp_register_apps();
    TEST_ASSERT_EQ(E_OS_ID, osEE_app_register((ApplicationType)99U,
                                              &mp_app1_db));

    TEST_ASSERT_EQ(1U, GetApplicationID(0U));
    TEST_ASSERT_EQ(2U, GetApplicationID(2U));
    TEST_ASSERT_EQ(INVALID_APPLICATION, GetApplicationID(99U));
    TEST_ASSERT_EQ(INVALID_APPLICATION, GetApplicationID(INVALID_TASK));
    osEE_set_current_application(2U);
    TEST_ASSERT_EQ(2U, GetCurrentApplicationID());
    TEST_ASSERT_EQ(2U, osEE_get_current_app_id());

    /* Task/ISR ACL derived from app task/ISR2 tables. */
    TEST_ASSERT_EQ(E_OK, CheckObjectAccess(1U, OSEE_OBJECT_ID_TASK(0U),
                                           OSEE_ACCESS_READ));
    TEST_ASSERT_EQ(E_OS_ACCESS, CheckObjectAccess(2U,
                                                  OSEE_OBJECT_ID_TASK(0U),
                                                  OSEE_ACCESS_READ));
    TEST_ASSERT_EQ(E_OK, CheckObjectAccess(0U, OSEE_OBJECT_ID_TASK(0U),
                                           OSEE_ACCESS_READ));
    TEST_ASSERT_EQ(E_OK, CheckObjectOwnership(1U, OSEE_OBJECT_ID_TASK(1U)));
    TEST_ASSERT_EQ(E_OS_ACCESS, CheckObjectOwnership(2U,
                                                     OSEE_OBJECT_ID_TASK(1U)));
    TEST_ASSERT_EQ(E_OK, CheckObjectAccess(2U, OSEE_OBJECT_ID_ISR(3U),
                                           OSEE_ACCESS_EXEC));

    /* Explicit object ACL bitmaps. */
    (void)memset(&acl, 0, sizeof(acl));
    acl.object_type = OSEE_OBJECT_RESOURCE;
    acl.object_index = 0U;
    acl.owner_app_id = 1U;
    acl.access_mask[OSEE_ACCESS_TYPE_READ] = (1UL << 1U);
    acl.access_mask[OSEE_ACCESS_TYPE_WRITE] = (1UL << 1U);
    TEST_ASSERT_EQ(E_OK, osEE_acl_register_object(
                             OSEE_OBJECT_ID_RESOURCE(0U), &acl));
    TEST_ASSERT_EQ(E_OK, CheckObjectAccess(1U, OSEE_OBJECT_ID_RESOURCE(0U),
                                           OSEE_ACCESS_READ));
    TEST_ASSERT_EQ(E_OS_ACCESS, CheckObjectAccess(
                                    2U, OSEE_OBJECT_ID_RESOURCE(0U),
                                    OSEE_ACCESS_READ));
    TEST_ASSERT(osEE_check_object_access_by_type(
                    OSEE_OBJECT_RESOURCE, 0U, 1U, OSEE_ACCESS_WRITE) == TRUE);
    TEST_ASSERT_EQ(E_OK, osEE_acl_set_object_access(
                             OSEE_OBJECT_ID_RESOURCE(0U), OSEE_ACCESS_READ,
                             (1UL << 1U) | (1UL << 2U)));
    TEST_ASSERT_EQ(E_OK, CheckObjectAccess(2U, OSEE_OBJECT_ID_RESOURCE(0U),
                                           OSEE_ACCESS_READ));
    TEST_ASSERT(osEE_acl_get_object(OSEE_OBJECT_ID_RESOURCE(0U)) != NULL);
    TEST_ASSERT_EQ(E_OK, osEE_acl_set_object_owner(
                             OSEE_OBJECT_ID_RESOURCE(0U), 2U));
    TEST_ASSERT_EQ(E_OS_ACCESS, CheckObjectOwnership(
                                    1U, OSEE_OBJECT_ID_RESOURCE(0U)));
    TEST_ASSERT_EQ(E_OK, CheckObjectOwnership(2U,
                                              OSEE_OBJECT_ID_RESOURCE(0U)));
    TEST_ASSERT_EQ(E_OS_ID, CheckObjectAccess(99U,
                                              OSEE_OBJECT_ID_RESOURCE(0U),
                                              OSEE_ACCESS_READ));

    /* Task/ISR memory access checks. */
    TEST_ASSERT_EQ(E_OK, CheckTaskMemoryAccess(
                             0U, (OsEE_addr)(uintptr_t)0x10000010U, 16U,
                             OSEE_ACCESS_READ));
    TEST_ASSERT_EQ(E_OS_ACCESS, CheckTaskMemoryAccess(
                                    0U, (OsEE_addr)(uintptr_t)0x10000010U,
                                    16U, OSEE_ACCESS_WRITE));
    TEST_ASSERT_EQ(E_OK, CheckTaskMemoryAccess(
                             0U, (OsEE_addr)(uintptr_t)0x20000010U, 16U,
                             OSEE_ACCESS_WRITE));
    TEST_ASSERT_EQ(E_OS_ACCESS, CheckTaskMemoryAccess(
                                    0U, (OsEE_addr)(uintptr_t)0x20000010U,
                                    16U, OSEE_ACCESS_EXEC));
    TEST_ASSERT_EQ(E_OK, CheckTaskMemoryAccess(
                             0U, (OsEE_addr)(uintptr_t)0x1000FFF0U, 16U,
                             OSEE_ACCESS_EXEC));
    TEST_ASSERT_EQ(E_OS_ACCESS, CheckTaskMemoryAccess(
                                    0U, (OsEE_addr)(uintptr_t)0x1000FFF8U,
                                    16U, OSEE_ACCESS_READ));
    TEST_ASSERT_EQ(E_OS_ID, CheckTaskMemoryAccess(
                                99U, (OsEE_addr)(uintptr_t)0x10000000U, 4U,
                                OSEE_ACCESS_READ));
    TEST_ASSERT_EQ(E_OK, CheckISRMemoryAccess(
                             3U, (OsEE_addr)(uintptr_t)0x30000000U, 4U,
                             OSEE_ACCESS_EXEC));
    TEST_ASSERT_EQ(E_OS_ID, CheckISRMemoryAccess(
                                0U, (OsEE_addr)(uintptr_t)0x30000000U, 4U,
                                OSEE_ACCESS_EXEC));
}

static void test_mp_app_lifecycle(void)
{
    TEST_BEGIN("MP H1: app terminate/restart state machine and cleanup");
    mp_prepare();
    mp_app1_db.restart_task = 1U;
    mp_app1_db.p_startup_hook = mp_app1_startup;
    mp_register_apps();

    osEE_app_startup_all();
    osEE_app_startup_all();
    TEST_ASSERT_EQ(1U, mp_app1_startup_calls);

    mp_tcbs[0].status = OSEE_TASK_RUNNING;
    mp_tcbs[0].current_num_of_act = 2U;
    mp_tcbs[1].status = OSEE_TASK_READY;
    mp_tcbs[1].current_num_of_act = 1U;
    mp_tcbs[2].status = OSEE_TASK_RUNNING;
    mp_tcbs[2].current_num_of_act = 1U;
    mp_tcbs[3].status = OSEE_TASK_RUNNING;
    mp_tcbs[3].current_num_of_act = 1U;
#if defined(OSEE_HAS_ALARMS)
    mp_alarm_cb.super.active = OSEE_TRUE;
    mp_alarm_cb.super.p_next = NULL;
    mp_counter_cb.trigger_queue = &mp_alarm_db.super;
#endif

    osEE_set_current_application(1U);
    TEST_ASSERT_EQ(E_OK, TerminateApplication(1U, OSEE_NO_RESTART));
    TEST_ASSERT_EQ(OSEE_APP_TERMINATED, osEE_get_application_state(1U));
    TEST_ASSERT_EQ(OSEE_APP_TERMINATED, GetApplicationState(1U));
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, mp_tcbs[0].status);
    TEST_ASSERT_EQ(0U, mp_tcbs[0].current_num_of_act);
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, mp_tcbs[1].status);
    TEST_ASSERT_EQ(0U, mp_tcbs[1].current_num_of_act);
    TEST_ASSERT_EQ(1U, mp_tcbs[2].status == OSEE_TASK_RUNNING ? 1U : 0U);
    TEST_ASSERT_EQ(1U, mp_tcbs[3].status == OSEE_TASK_RUNNING ? 1U : 0U);
    TEST_ASSERT_EQ(1U, mp_app1_shutdown_calls);
    TEST_ASSERT_EQ(E_OK, mp_app1_shutdown_error);
#if defined(OSEE_HAS_ALARMS)
    TEST_ASSERT(mp_alarm_cb.super.active == OSEE_FALSE);
    TEST_ASSERT(mp_counter_cb.trigger_queue == NULL);
#endif
    TEST_ASSERT_EQ(E_OS_STATE, AllowAccess());

    /* Non-trusted application cannot terminate another application. */
    osEE_set_current_application(2U);
    TEST_ASSERT_EQ(E_OS_ACCESS, TerminateApplication(1U, OSEE_NO_RESTART));
    TEST_ASSERT_EQ(OSEE_APP_TERMINATED, osEE_get_application_state(1U));

    /* Trusted app 0 restarts app 1; restart task becomes active. */
    osEE_set_current_application(0U);
    TEST_ASSERT_EQ(E_OK, TerminateApplication(1U, OSEE_RESTART));
    TEST_ASSERT_EQ(OSEE_APP_RESTARTING, osEE_get_application_state(1U));
    TEST_ASSERT_EQ(OSEE_TASK_READY, mp_tcbs[1].status);
    TEST_ASSERT_EQ(1U, mp_tcbs[1].current_num_of_act);
    TEST_ASSERT_EQ(1U, mp_app1_shutdown_calls);
    TEST_ASSERT_EQ(E_OS_VALUE, TerminateApplication(1U, (RestartType)7U));

    osEE_set_current_application(1U);
    TEST_ASSERT_EQ(E_OK, AllowAccess());
    TEST_ASSERT_EQ(OSEE_APP_ACCESSIBLE, osEE_get_application_state(1U));
    TEST_ASSERT_EQ(E_OS_STATE, AllowAccess());

    /* Shutdown all invokes every application shutdown hook. */
    osEE_app_shutdown_all(E_OS_STATE);
    TEST_ASSERT_EQ(2U, mp_app1_shutdown_calls);
    TEST_ASSERT_EQ(E_OS_STATE, mp_app1_shutdown_error);
    TEST_ASSERT_EQ(1U, mp_app2_shutdown_calls);
    TEST_ASSERT_EQ(E_OS_STATE, mp_app2_shutdown_error);
}

/*==============================================================================
 * H2: Trusted functions
 *============================================================================*/

static void test_mp_trusted_functions(void)
{
    TrustedFunctionParameter param;
    TrustedFunctionParameter kernel_param;

    TEST_BEGIN("MP H2: trusted function context, priority cap, nesting and "
               "cross-core");
    mp_prepare();
    mp_fill_app(&mp_app2_db, 2U, OSEE_TRUE,
                OSEE_ACCESS_READ | OSEE_ACCESS_WRITE);
    mp_app2_db.app_prio = 4U;
    mp_app2_db.code_start = (OsEE_addr)(uintptr_t)0x30000000U;
    mp_app2_db.code_end = (OsEE_addr)(uintptr_t)0x30010000U;
    mp_app2_db.data_start = (OsEE_addr)(uintptr_t)0x40000000U;
    mp_app2_db.data_end = (OsEE_addr)(uintptr_t)0x40010000U;
    mp_register_apps();

    mp_tf_calls = 0U;
    mp_tf_nested_calls = 0U;
    mp_tf_seen_app = INVALID_APPLICATION;
    mp_tf_seen_prio = 0U;
    mp_tf_seen_counter = 0U;
    mp_tf_nested_seen_counter = 0U;
    mp_tf_run_nested = FALSE;
    mp_tcbs[0].current_prio = 10U;
    osEE_set_current_application(1U);

    TEST_ASSERT_EQ(E_OK, osEE_trusted_function_register(
                             0U, 2U, mp_trusted_func));
    TEST_ASSERT_EQ(E_OS_PARAM_POINTER,
                   CallTrustedFunction((TrustedFunctionIndexType)0U, NULL));
    TEST_ASSERT_EQ(E_OS_ID, CallTrustedFunction(
                                (TrustedFunctionIndexType)7U, &param));

    param.num_param = 0x1234U;
    TEST_ASSERT_EQ(E_OK, CallTrustedFunction((TrustedFunctionIndexType)0U,
                                             &param));
    TEST_ASSERT_EQ(1U, mp_tf_calls);
    TEST_ASSERT_EQ(2U, mp_tf_seen_app);
    TEST_ASSERT_EQ(4U, mp_tf_seen_prio);
    TEST_ASSERT_EQ(1U, mp_tf_seen_counter);
    TEST_ASSERT_EQ(0x1234U, mp_tf_seen_param);
    TEST_ASSERT_EQ(0x5678U, param.num_param);
    TEST_ASSERT_EQ(10U, mp_tcbs[0].current_prio);
    TEST_ASSERT_EQ(1U, osEE_get_current_application_id());
    TEST_ASSERT_EQ(0U, osEE_app_cb[2].trusted_func_calls_counter);
    TEST_ASSERT_EQ(NULL_PTR, (void *)osEE_trusted_function_get(7U));
    TEST_ASSERT(osEE_trusted_function_get(0U) != NULL);

    /* Nested trusted function calls restore each nesting level. */
    mp_tf_run_nested = TRUE;
    mp_tf_inner_param = 0xAAAAU;
    TEST_ASSERT_EQ(E_OK, osEE_trusted_function_register(
                             2U, 2U, mp_trusted_nested));
    TEST_ASSERT_EQ(E_OK, CallTrustedFunction((TrustedFunctionIndexType)0U,
                                             &param));
    TEST_ASSERT_EQ(2U, mp_tf_calls);
    TEST_ASSERT_EQ(1U, mp_tf_nested_calls);
    TEST_ASSERT_EQ(2U, mp_tf_nested_seen_counter);
    TEST_ASSERT_EQ(4U, mp_tf_seen_prio);
    TEST_ASSERT_EQ(10U, mp_tcbs[0].current_prio);
    TEST_ASSERT_EQ(0U, osEE_app_cb[2].trusted_func_calls_counter);

    /* Parameter check rejects a NULL payload. */
    TEST_ASSERT_EQ(E_OK, osEE_trusted_function_register_ex(
                             1U, 2U, 0x100U, mp_trusted_nested, OSEE_TRUE));
    param.p_param = NULL;
    TEST_ASSERT_EQ(E_OS_PARAM_POINTER,
                   osEE_call_trusted_function(1U, param));

    /* Cross-core target application is rejected. */
    mp_tf_calls = 0U;
    TEST_ASSERT_EQ(E_OK, osEE_trusted_function_register(
                             3U, 3U, mp_trusted_func));
    param.num_param = 1U;
    TEST_ASSERT_EQ(E_OS_ACCESS, CallTrustedFunction(
                                    (TrustedFunctionIndexType)3U, &param));
    TEST_ASSERT_EQ(0U, mp_tf_calls);

    /* Kernel context: current app restored to INVALID after the call. */
    osEE_set_current_application(INVALID_APPLICATION);
    mp_tf_calls = 0U;
    kernel_param.num_param = 0x2222U;
    TEST_ASSERT_EQ(E_OK, CallTrustedFunction(
                                (TrustedFunctionIndexType)0U, &kernel_param));
    TEST_ASSERT_EQ(1U, mp_tf_calls);
    TEST_ASSERT_EQ(INVALID_APPLICATION,
                   osEE_get_current_application_id());

    /* Terminated target application is rejected. */
    osEE_set_current_application(0U);
    TEST_ASSERT_EQ(E_OK, TerminateApplication(2U, OSEE_NO_RESTART));
    TEST_ASSERT_EQ(E_OS_ACCESS, CallTrustedFunction(
                                    (TrustedFunctionIndexType)0U, &param));
}

/*==============================================================================
 * H4: ProtectionHook policy aliases and unified entry
 *============================================================================*/

static void test_mp_protection_policy_aliases(void)
{
    TEST_BEGIN("MP H4: ProtectionHook policy aliases and direct error entry");
    mp_prepare();
    TEST_ASSERT_EQ(OSEE_PROTECTION_RESTART_APPLICATION, PRO_RESTART);
    TEST_ASSERT_EQ(OSEE_PROTECTION_TERMINATE_APPLICATION, PRO_TERMINATE_APPL);
    TEST_ASSERT_EQ(OSEE_PROTECTION_SHUTDOWN, PRO_SHUTDOWN);
    TEST_ASSERT_EQ(OSEE_PROTECTION_SHUTDOWN_ALL_CORES,
                   PRO_SHUTDOWN_ALL_CORES);
    mp_policy = OSEE_PROTECTION_IGNORE;
    TEST_ASSERT_EQ(E_OK, osEE_ar_call_protection_error(
                             E_OS_PROTECTION_PERIPHERAL, 0x11U, 0x22U));
    TEST_ASSERT_EQ(1U, mp_hook_calls);
    TEST_ASSERT_EQ(E_OS_PROTECTION_PERIPHERAL, mp_hook_error);
    TEST_ASSERT(mp_hook_param1 == 0U);
}

/*==============================================================================
 * H5: Peripheral protection
 *============================================================================*/

static uint32_t mp_periph_mem[8];
static uint32_t mp_other_mem[2];

static void test_mp_peripheral_protection(void)
{
    uint8_t *p_bytes = (uint8_t *)mp_periph_mem;
    uint16_t *p_half = (uint16_t *)mp_periph_mem;

    TEST_BEGIN("MP H5: peripheral range/ACL checks and Read/Write/Modify");
    mp_prepare();
    mp_app1_db.periph_start = (OsEE_addr)&mp_periph_mem[0];
    mp_app1_db.periph_end = (OsEE_addr)&mp_periph_mem[8];
    mp_app1_db.access_mask = OSEE_ACCESS_READ | OSEE_ACCESS_WRITE;
    mp_app2_db.periph_start = (OsEE_addr)&mp_periph_mem[0];
    mp_app2_db.periph_end = (OsEE_addr)&mp_periph_mem[8];
    mp_app2_db.access_mask = OSEE_ACCESS_READ;
    mp_register_apps();

    (void)memset(mp_periph_mem, 0, sizeof(mp_periph_mem));
    osEE_set_current_application(1U);
    WritePeripheral32((uintptr_t)&mp_periph_mem[2], 0x11223344UL);
    TEST_ASSERT_EQ(0x11223344UL, ReadPeripheral32(
                                     (uintptr_t)&mp_periph_mem[2]));
    ModifyPeripheral32((uintptr_t)&mp_periph_mem[2], 0xFFFF0000UL,
                       0xAABB0000UL);
    TEST_ASSERT_EQ(0xAABB3344UL, ReadPeripheral32(
                                     (uintptr_t)&mp_periph_mem[2]));
    WritePeripheral8((uintptr_t)&p_bytes[2], 0x5AU);
    TEST_ASSERT_EQ(0x5AU, ReadPeripheral8((uintptr_t)&p_bytes[2]));
    ModifyPeripheral8((uintptr_t)&p_bytes[2], 0x0FU, 0x03U);
    TEST_ASSERT_EQ(0x53U, ReadPeripheral8((uintptr_t)&p_bytes[2]));
    WritePeripheral16((uintptr_t)&p_half[8], 0xBEEFU);
    TEST_ASSERT_EQ(0xBEEFU, ReadPeripheral16((uintptr_t)&p_half[8]));
    ModifyPeripheral16((uintptr_t)&p_half[8], 0xFF00U, 0x1200U);
    TEST_ASSERT_EQ(0x12EFU, ReadPeripheral16((uintptr_t)&p_half[8]));
    TEST_ASSERT_EQ(0U, mp_hook_calls);

    /* Read-only app: read allowed, write/modify denied with E_OS_ACCESS. */
    osEE_set_current_application(2U);
    TEST_ASSERT_EQ(0xAABB3344UL,
                   ReadPeripheral32((uintptr_t)&mp_periph_mem[2]));
    WritePeripheral32((uintptr_t)&mp_periph_mem[3], 0xCAFEBABEUL);
    TEST_ASSERT_EQ(1U, mp_hook_calls);
    TEST_ASSERT_EQ(E_OS_ACCESS, mp_hook_error);
    TEST_ASSERT(mp_periph_mem[3] == 0U);
    ModifyPeripheral32((uintptr_t)&mp_periph_mem[2], 0xFFFFFFFFUL, 0U);
    TEST_ASSERT_EQ(2U, mp_hook_calls);
    TEST_ASSERT_EQ(E_OS_ACCESS, mp_hook_error);
    TEST_ASSERT_EQ(0xAABB3344UL, mp_periph_mem[2]);

    /* Range violations: outside range and crossing the end boundary. */
    TEST_ASSERT_EQ(0U, ReadPeripheral32((uintptr_t)&mp_other_mem[0]));
    TEST_ASSERT_EQ(3U, mp_hook_calls);
    TEST_ASSERT_EQ(E_OS_PROTECTION_PERIPHERAL, mp_hook_error);
    TEST_ASSERT_EQ(0U, ReadPeripheral32(
                           (uintptr_t)&p_bytes[30]));
    TEST_ASSERT_EQ(4U, mp_hook_calls);
    TEST_ASSERT_EQ(E_OS_PROTECTION_PERIPHERAL, mp_hook_error);
    WritePeripheral8((uintptr_t)&p_bytes[32], 1U);
    TEST_ASSERT_EQ(5U, mp_hook_calls);

    /* Kernel context bypasses application range/ACL checks. */
    osEE_set_current_application(INVALID_APPLICATION);
    WritePeripheral32((uintptr_t)&mp_other_mem[0], 0x12345678UL);
    TEST_ASSERT_EQ(0x12345678UL, ReadPeripheral32(
                                     (uintptr_t)&mp_other_mem[0]));
    TEST_ASSERT_EQ(5U, mp_hook_calls);
}

/*==============================================================================
 * H5: Stack monitoring
 *============================================================================*/

static void test_mp_stack_monitoring(void)
{
    OsEE_stack stack0[80];
    OsEE_stack stack1[64];
    OsEE_stack isr_stack[64];
    OsEE_stack *tos0 = stack0;
    OsEE_stack *bos0 = &stack0[63];
    OsEE_stack *tos1 = stack1;
    OsEE_stack *bos1 = &stack1[63];
    OsEE_stack *isr_tos = isr_stack;
    OsEE_stack *isr_bos = &isr_stack[63];

    TEST_BEGIN("MP H5: light/full stack monitoring, sentinel faults and peak");
    mp_prepare();
    mp_sdbs[0].p_bos = (OsEE_CTX *)bos0;
    mp_sdbs[0].stack_size = (size_t)((uint8_t *)bos0 - (uint8_t *)tos0);
    mp_scbs[0].p_tos = (OsEE_CTX *)&stack0[60];
    mp_sdbs[1].p_bos = (OsEE_CTX *)bos1;
    mp_sdbs[1].stack_size = (size_t)((uint8_t *)bos1 - (uint8_t *)tos1);
    mp_scbs[1].p_tos = (OsEE_CTX *)bos1;
    osEE_stack_init(tos0, bos0);
    osEE_stack_init(tos1, bos1);
    stack0[60] = 0x11111111UL;
    stack0[61] = 0x22222222UL;
    stack0[62] = 0x33333333UL;

    CCB.p_curr = &mp_tdbs[0];
    osEE_stack_monitoring_light(&CCB);
    TEST_ASSERT_EQ(0U, mp_hook_calls);
    TEST_ASSERT_EQ(12U, mp_scbs[0].stack_usage);
    stack0[58] = 0x44444444UL;
    osEE_stack_update_peak(0U);
    TEST_ASSERT_EQ(20U, mp_scbs[0].stack_usage);

    /* Corrupt the guard sentinel of task 0: light check reports it. */
    stack0[0] = 0x55555555UL;
    osEE_stack_monitoring_light(&CCB);
    TEST_ASSERT_EQ(1U, mp_hook_calls);
    TEST_ASSERT_EQ(E_OS_STACKFAULT, mp_hook_error);
    TEST_ASSERT(osEE_get_last_protection_param1() == 0U);
    stack0[0] = (OsEE_stack)OSEE_FILL_PATTERN;

    /* Full scan detects a corrupted task 1 stack. */
    stack1[0] = 0x66666666UL;
    osEE_stack_monitoring_all();
    TEST_ASSERT_EQ(2U, mp_hook_calls);
    TEST_ASSERT_EQ(E_OS_STACKFAULT, mp_hook_error);
    TEST_ASSERT(osEE_get_last_protection_param1() == 1U);
    stack1[0] = (OsEE_stack)OSEE_FILL_PATTERN;

    /* Full scan also checks registered ISR/exception/system contexts. */
    osEE_stack_init_context(OSEE_STACK_CONTEXT_ISR, isr_tos, isr_bos);
    isr_stack[0] = 0x77777777UL;
    osEE_stack_full_scan();
    TEST_ASSERT_EQ(3U, mp_hook_calls);
    TEST_ASSERT_EQ(E_OS_STACKFAULT, mp_hook_error);
    TEST_ASSERT(osEE_get_last_protection_param1() ==
                (uint32_t)OSEE_STACK_CONTEXT_ISR);
}

/*==============================================================================
 * H3: MMU driver
 *============================================================================*/

#if defined(__GNUC__)
static uint8_t mp_mmu_pool[4096U * 16U] __attribute__((aligned(4096)));
#else
static uint8_t mp_mmu_pool[4096U * 16U];
#endif

static void test_mp_mmu_driver(void)
{
    uint64_t phys;
    uint64_t attr;
    uint64_t size;

    TEST_BEGIN("MP H3: MMU 1GB/2MB/4KB split, attr update, unmap and query");
    TEST_ASSERT_EQ(-1, Mm_MmuInit((void *)(mp_mmu_pool + 1U), 4096U));
    TEST_ASSERT_EQ(-1, Mm_MmuInit(mp_mmu_pool, 100U));
    TEST_ASSERT_EQ(0, Mm_MmuInit(mp_mmu_pool, sizeof(mp_mmu_pool)));
    TEST_ASSERT(Mm_MmuGetBase() != NULL);
    TEST_ASSERT_EQ(-1, Mm_MmuMap(0x40000000ULL, 0x80000000ULL, 0ULL,
                                 MM_ATTR_NORMAL_RWX));
    TEST_ASSERT_EQ(-2, Mm_MmuMap(0x40000010ULL, 0x80000000ULL, 0x2000ULL,
                                 MM_ATTR_NORMAL_RWX));

    TEST_ASSERT_EQ(0, Mm_MmuMap(0x40000000ULL, 0x80000000ULL,
                                MM_BLOCK_SIZE_2M, MM_ATTR_NORMAL_RWX));
    TEST_ASSERT_EQ(0, Mm_MmuQuery(0x40000000ULL, &phys, &attr, &size));
    TEST_ASSERT_EQ(0x80000000ULL, phys);
    TEST_ASSERT_EQ(MM_BLOCK_SIZE_2M, size);
    TEST_ASSERT(((attr & (3ULL << 6)) == MM_ATTR_AP_RW_EL1) ? 1 : 0);
    TEST_ASSERT_EQ(0, Mm_MmuQuery(0x40123000ULL, &phys, &attr, &size));
    TEST_ASSERT_EQ(0x80123000ULL, phys);
    TEST_ASSERT_EQ(MM_BLOCK_SIZE_2M, size);

    TEST_ASSERT_EQ(0, Mm_MmuUpdateMap(0x40001000ULL, MM_PAGE_SIZE,
                                      MM_ATTR_NORMAL_RO));
    TEST_ASSERT_EQ(0, Mm_MmuQuery(0x40001000ULL, &phys, &attr, &size));
    TEST_ASSERT_EQ(0x80001000ULL, phys);
    TEST_ASSERT_EQ(MM_PAGE_SIZE, size);
    TEST_ASSERT(((attr & (3ULL << 6)) == MM_ATTR_AP_RO_EL1) ? 1 : 0);
    TEST_ASSERT(((attr & MM_ATTR_XN) != 0ULL) ? 1 : 0);
    TEST_ASSERT_EQ(0, Mm_MmuQuery(0x40002000ULL, &phys, &attr, &size));
    TEST_ASSERT_EQ(0x80002000ULL, phys);
    TEST_ASSERT_EQ(MM_PAGE_SIZE, size);
    TEST_ASSERT(((attr & (3ULL << 6)) == MM_ATTR_AP_RW_EL1) ? 1 : 0);

    TEST_ASSERT_EQ(0, Mm_MmuMap(0x50000000ULL, 0x90000000ULL,
                                MM_PAGE_SIZE, MM_ATTR_DEVICE_RW));
    TEST_ASSERT_EQ(0, Mm_MmuQuery(0x50000000ULL, &phys, &attr, &size));
    TEST_ASSERT_EQ(0x90000000ULL, phys);
    TEST_ASSERT_EQ(MM_PAGE_SIZE, size);
    TEST_ASSERT_EQ(0, Mm_MmuUnmap(0x50000000ULL, MM_PAGE_SIZE));
    TEST_ASSERT(Mm_MmuQuery(0x50000000ULL, &phys, &attr, &size) < 0);

    /* 1GB block mapping and partial update causes hierarchical split. */
    TEST_ASSERT_EQ(0, Mm_MmuMap(0xC0000000ULL, 0x40000000ULL,
                                MM_BLOCK_SIZE_1G, MM_ATTR_NORMAL_RWX));
    TEST_ASSERT_EQ(0, Mm_MmuQuery(0xC0000000ULL, &phys, &attr, &size));
    TEST_ASSERT_EQ(MM_BLOCK_SIZE_1G, size);
    TEST_ASSERT_EQ(0, Mm_MmuUpdateMap(0xC0001000ULL, MM_PAGE_SIZE,
                                      MM_ATTR_NORMAL_RO));
    TEST_ASSERT_EQ(0, Mm_MmuQuery(0xC0001000ULL, &phys, &attr, &size));
    TEST_ASSERT_EQ(0x40001000ULL, phys);
    TEST_ASSERT_EQ(MM_PAGE_SIZE, size);
    TEST_ASSERT(((attr & (3ULL << 6)) == MM_ATTR_AP_RO_EL1) ? 1 : 0);
    TEST_ASSERT_EQ(0, Mm_MmuQuery(0xE0000000ULL, &phys, &attr, &size));
    TEST_ASSERT_EQ(0x60000000ULL, phys);
    TEST_ASSERT_EQ(MM_BLOCK_SIZE_2M, size);
    TEST_ASSERT_EQ(0, Mm_MmuUnmap(0xC0000000ULL, MM_BLOCK_SIZE_1G));
    TEST_ASSERT(Mm_MmuQuery(0xC0000000ULL, &phys, &attr, &size) < 0);
    TEST_ASSERT(Mm_MmuQuery(0xE0000000ULL, &phys, &attr, &size) < 0);

    /* Specification wrappers. */
    TEST_ASSERT_EQ(E_OK, osEE_mmu_init(mp_mmu_pool, sizeof(mp_mmu_pool)));
    TEST_ASSERT_EQ(E_OK, osEE_mmu_map(0x60000000U, 0xA0000000U,
                                      0x2000U, (uint32_t)MM_ATTR_NORMAL_RWX));
    TEST_ASSERT_EQ(E_OK, osEE_mmu_update_attr(0x60001000U,
                                              (uint32_t)MM_ATTR_NORMAL_RO));
    TEST_ASSERT_EQ(0, Mm_MmuQuery(0x60001000ULL, &phys, &attr, &size));
    TEST_ASSERT_EQ(0xA0001000ULL, phys);
    TEST_ASSERT_EQ(E_OK, osEE_mmu_unmap(0x60000000U, 0x2000U));
    TEST_ASSERT(Mm_MmuQuery(0x60000000ULL, &phys, &attr, &size) < 0);
    TEST_ASSERT(Mm_MmuIsEnabled() == 0);
    Mm_MmuEnable();
    TEST_ASSERT(Mm_MmuIsEnabled() != 0);
    Mm_MmuDisable();
    TEST_ASSERT(Mm_MmuIsEnabled() == 0);
}

/*==============================================================================
 * H3: SMMU driver
 *============================================================================*/

#if defined(__GNUC__)
static uint8_t mp_smmu_pool[64U * 1024U] __attribute__((aligned(64)));
#else
static uint8_t mp_smmu_pool[64U * 1024U];
#endif

static void test_mp_smmu_driver(void)
{
    uint64_t pa;
    uint32_t attr;

    TEST_BEGIN("MP H3: SMMU StreamID/STE/CD mapping, attributes and unmap");
    TEST_ASSERT_EQ(-1, Mm_SmmuInit(0U, NULL, 0U));
    TEST_ASSERT_EQ(0, Mm_SmmuInit(0U, mp_smmu_pool, sizeof(mp_smmu_pool)));
    TEST_ASSERT_EQ(-1, Mm_SmmuMap(64U, 0x10000000ULL, 0x20000000ULL,
                                  0x1000ULL, MM_SMMU_ATTR_DEFAULT));
    TEST_ASSERT_EQ(-2, Mm_SmmuMap(3U, 0x10000010ULL, 0x20000000ULL,
                                  0x1000ULL, MM_SMMU_ATTR_DEFAULT));

    TEST_ASSERT_EQ(0, Mm_SmmuMap(3U, 0x10000000ULL, 0x20000000ULL,
                                 0x2000ULL,
                                 MM_SMMU_ATTR_RW | MM_SMMU_ATTR_XN));
    TEST_ASSERT(Mm_SmmuGetSte(3U) != NULL);
    TEST_ASSERT((Mm_SmmuGetSte(3U)[0] & 1ULL) != 0ULL);
    TEST_ASSERT(Mm_SmmuGetSte(3U)[1] != 0ULL);
    TEST_ASSERT(Mm_SmmuGetCd(3U) != NULL);
    TEST_ASSERT(Mm_SmmuGetCd(3U)[1] != 0ULL);
    TEST_ASSERT_EQ(0, Mm_SmmuQuery(3U, 0x10000000ULL, &pa, &attr));
    TEST_ASSERT_EQ(0x20000000ULL, pa);
    TEST_ASSERT(((attr & MM_SMMU_ATTR_XN) != 0U) ? 1 : 0);
    TEST_ASSERT_EQ(0, Mm_SmmuQuery(3U, 0x10001FFCULL, &pa, &attr));
    TEST_ASSERT_EQ(0x20001FFCULL, pa);
    TEST_ASSERT(Mm_SmmuQuery(5U, 0x10000000ULL, &pa, &attr) < 0);
    TEST_ASSERT(Mm_SmmuGetSte(5U) == NULL ||
                ((Mm_SmmuGetSte(5U)[0] & 1ULL) == 0ULL));

    TEST_ASSERT_EQ(0, Mm_SmmuMap(5U, 0x30000000ULL, 0x40000000ULL,
                                 0x1000ULL, MM_SMMU_ATTR_RO));
    TEST_ASSERT_EQ(0, Mm_SmmuQuery(5U, 0x30000000ULL, &pa, &attr));
    TEST_ASSERT_EQ(0x40000000ULL, pa);
    TEST_ASSERT(((attr & MM_SMMU_ATTR_RO) != 0U) ? 1 : 0);
    TEST_ASSERT_EQ(0, Mm_SmmuUnmap(3U, 0x10000000ULL, 0x1000ULL));
    TEST_ASSERT(Mm_SmmuQuery(3U, 0x10000000ULL, &pa, &attr) < 0);
    TEST_ASSERT_EQ(0, Mm_SmmuQuery(3U, 0x10001000ULL, &pa, &attr));
    TEST_ASSERT_EQ(0x20001000ULL, pa);

    TEST_ASSERT_EQ(0, Mm_SmmuEnable());
    TEST_ASSERT(Mm_SmmuIsEnabled() != 0);
    TEST_ASSERT_EQ(0, Mm_SmmuDisable());
    TEST_ASSERT(Mm_SmmuIsEnabled() == 0);

    TEST_ASSERT_EQ(0, osEE_smmu_init(0U, mp_smmu_pool, sizeof(mp_smmu_pool)));
    TEST_ASSERT_EQ(E_OK, osEE_smmu_map(7U, 0x50000000U, 0x60000000U,
                                       0x1000U, MM_SMMU_ATTR_DEFAULT));
    TEST_ASSERT_EQ(0, Mm_SmmuQuery(7U, 0x50000000ULL, &pa, &attr));
    TEST_ASSERT_EQ(0x60000000ULL, pa);
    TEST_ASSERT_EQ(E_OK, osEE_smmu_unmap(7U, 0x50000000U, 0x1000U));
    TEST_ASSERT(Mm_SmmuQuery(7U, 0x50000000ULL, &pa, &attr) < 0);
}

/*==============================================================================
 * H3: MPU/PMP and task-switch context
 *============================================================================*/

static void test_mp_mpu_pmp_and_task_switch(void)
{
    const Mm_MpuRegionType *p_region;
    const Mm_PmpRegionType *p_pmp;

    TEST_BEGIN("MP H3: MPU/PMP region programming, switch and validation");
    mp_prepare();
    mp_app1_db.code_start = (OsEE_addr)(uintptr_t)0x10000000U;
    mp_app1_db.code_end = (OsEE_addr)(uintptr_t)0x10010000U;
    mp_app1_db.data_start = (OsEE_addr)(uintptr_t)0x20000000U;
    mp_app1_db.data_end = (OsEE_addr)(uintptr_t)0x20020000U;
    mp_app1_db.periph_start = (OsEE_addr)(uintptr_t)0x40000000U;
    mp_app1_db.periph_end = (OsEE_addr)(uintptr_t)0x40010000U;
    mp_app2_db.code_start = (OsEE_addr)(uintptr_t)0x30000000U;
    mp_app2_db.code_end = (OsEE_addr)(uintptr_t)0x30010000U;
    mp_app2_db.data_start = (OsEE_addr)(uintptr_t)0x40000000U;
    mp_app2_db.data_end = (OsEE_addr)(uintptr_t)0x40010000U;
    mp_register_apps();

    TEST_ASSERT_EQ(0, Mm_MpuInit());
    TEST_ASSERT_EQ(0, Mm_PmpInit());
    TEST_ASSERT_EQ(-1, Mm_MpuSetRegion(0U, 0x10000010U, 0x1000U,
                                       MM_MPU_ATTR_ENABLE |
                                       MM_MPU_ATTR_RW));
    TEST_ASSERT_EQ(-1, Mm_MpuSetRegion(16U, 0x10000000U, 0x1000U,
                                       MM_MPU_ATTR_ENABLE));
    TEST_ASSERT_EQ(-1, Mm_PmpSetRegion(0U, 0x10000010U, 0x1000U,
                                       MM_PMP_ATTR_R | MM_PMP_ATTR_NAPOT));
    TEST_ASSERT_EQ(-1, Mm_PmpSetRegion(0U, 0x10000000U, 0x1001U,
                                       MM_PMP_ATTR_R | MM_PMP_ATTR_NAPOT));

    osEE_hal_mp_setup_app_ranges(1U, OSEE_TRUE);
    TEST_ASSERT(Mm_MpuIsEnabled() != 0);
    TEST_ASSERT(Mm_PmpIsEnabled() != 0);
    p_region = Mm_MpuGetRegion(0U);
    TEST_ASSERT(p_region != NULL);
    TEST_ASSERT_EQ(1U, p_region->enabled);
    TEST_ASSERT(p_region->base == (uintptr_t)0x10000000U);
    TEST_ASSERT_EQ(0x10000U, p_region->size);
    TEST_ASSERT((p_region->attributes & MM_MPU_ATTR_RO) != 0U);
    TEST_ASSERT((p_region->attributes & MM_MPU_ATTR_XN) == 0U);
    p_region = Mm_MpuGetRegion(1U);
    TEST_ASSERT(p_region->base == (uintptr_t)0x20000000U);
    TEST_ASSERT_EQ(0x20000U, p_region->size);
    TEST_ASSERT((p_region->attributes & MM_MPU_ATTR_RW) != 0U);
    TEST_ASSERT((p_region->attributes & MM_MPU_ATTR_XN) != 0U);
    p_region = Mm_MpuGetRegion(2U);
    TEST_ASSERT((p_region->attributes & MM_MPU_ATTR_DEVICE) != 0U);
    TEST_ASSERT_EQ(0U, Mm_MpuGetRegion(3U)->enabled);
    p_pmp = Mm_PmpGetRegion(0U);
    TEST_ASSERT(p_pmp != NULL);
    TEST_ASSERT_EQ(1U, p_pmp->enabled);
    TEST_ASSERT(p_pmp->base == (uintptr_t)0x10000000U);
    TEST_ASSERT((p_pmp->attributes & MM_PMP_ATTR_R) != 0U);
    TEST_ASSERT((p_pmp->attributes & MM_PMP_ATTR_X) != 0U);
    TEST_ASSERT((p_pmp->attributes & MM_PMP_ATTR_NAPOT) != 0U);
    p_pmp = Mm_PmpGetRegion(2U);
    TEST_ASSERT(p_pmp->base == (uintptr_t)0x40000000U);
    TEST_ASSERT_EQ(0U, Mm_PmpGetRegion(3U)->enabled);

    osEE_hal_mp_setup_app_ranges(1U, OSEE_FALSE);
    TEST_ASSERT(Mm_MpuIsEnabled() == 0);
    TEST_ASSERT(Mm_PmpIsEnabled() == 0);

    /* Task switch to app 2 switches the active memory ranges. */
    osEE_hal_mp_setup_ranges(&CDB, &mp_tdbs[2]);
    TEST_ASSERT_EQ(2U, osEE_get_current_application_id());
    TEST_ASSERT(Mm_MpuIsEnabled() != 0);
    TEST_ASSERT(Mm_MpuGetRegion(0U)->base == (uintptr_t)0x30000000U);
    TEST_ASSERT(Mm_PmpGetRegion(0U)->base == (uintptr_t)0x30000000U);

    /* Legacy HAL app switch path. */
    TEST_ASSERT_EQ(0, Mm_MpuSwitchApp(9U));
    TEST_ASSERT(Mm_MpuGetRegion(0U)->base == (uintptr_t)0x30000000U);
    TEST_ASSERT_EQ(0, Mm_PmpSwitchApp(9U));
    TEST_ASSERT(Mm_PmpGetRegion(0U)->base == (uintptr_t)0x50000000U);
    TEST_ASSERT_EQ(0U, Mm_PmpGetRegion(1U)->enabled);
    TEST_ASSERT_EQ(-1, Mm_MpuSwitchApp(10U));
    TEST_ASSERT_EQ(-1, Mm_PmpSwitchApp(10U));
}

void run_os_memory_protection_tests(void)
{
    test_mp_app_acl_and_service_api();
    test_mp_app_lifecycle();
    test_mp_trusted_functions();
    test_mp_protection_policy_aliases();
    test_mp_peripheral_protection();
    test_mp_stack_monitoring();
    test_mp_mmu_driver();
    test_mp_smmu_driver();
    test_mp_mpu_pmp_and_task_switch();
}
