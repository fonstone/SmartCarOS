/**
 * @file    test_os_startup.c
 * @brief   SmartCarOs OS start/shutdown, barrier, autostart, idle and mode tests.
 */

#include "test_framework.h"

#include "ee_internal.h"
#include "ee_os_start_and_down_kernel.h"
#include "ee_oo_spinlock.h"
#include "ee_oo_schedule_table.h"
#include "ee_oo_protection.h"

#include <string.h>

/*==============================================================================
 * Global kernel descriptors required by the kernel translation units.
 *============================================================================*/

OsEE_KDB KDB;
OsEE_CDB CDB;
OsEE_KCB KCB;
OsEE_CCB CCB;

/*==============================================================================
 * Test fixture: four tasks (three application tasks + one Idle task).
 *============================================================================*/

#define TEST_TASK_COUNT         4U
#define TEST_TASK_IDLE          (TEST_TASK_COUNT - 1U)
#define TEST_SN_COUNT           8U

static OsEE_TCB test_tcbs[TEST_TASK_COUNT];
static OsEE_TDB test_tdbs[TEST_TASK_COUNT];
static OsEE_TDB * const test_tdb_ptrs[TEST_TASK_COUNT] = {
    &test_tdbs[0], &test_tdbs[1], &test_tdbs[2], &test_tdbs[3]
};
static OsEE_SN test_sns[TEST_SN_COUNT];

static OsEE_CounterCB test_counter_cb;
static OsEE_CounterDB test_counter_db;
static OsEE_CounterDB * const test_counter_ptrs[1] = { &test_counter_db };

static OsEE_AlarmCB test_alarm_cb;
static OsEE_AlarmDB test_alarm_db;
static OsEE_AlarmDB * const test_alarm_ptrs[1] = { &test_alarm_db };

static OsEE_TriggerCB test_st_trigger_cb;
static OsEE_TriggerDB test_st_trigger_db;

static OsEE_MCB test_mcb;
static OsEE_MDB test_mdb;
static OsEE_MDB * const test_res_ptrs[1] = { &test_mdb };
static OsEE_SDB test_sdb;

static OsEE_TDB * const test_auto_task_ptrs[1] = { &test_tdbs[0] };
static OsEE_autostart_trigger_info test_trigger_infos[2];
static OsEE_autostart_trigger test_auto_triggers[APP_MODE_NUM];
static OsEE_autostart_tdb test_auto_tdbs[APP_MODE_NUM];

/*==============================================================================
 * HAL / hook stubs and observation counters.
 *============================================================================*/

static OsEE_core_id test_core_id;
static OsEE_bool test_cpu_start_ok;
static int test_begin_prim_cnt;
static int test_end_prim_cnt;
static int test_disable_irq_cnt;
static int test_enable_irq_cnt;
static int test_suspend_irq_cnt;
static int test_resume_irq_cnt;
static int test_set_ipl_cnt;
static int test_prepare_ipl_cnt;
static int test_cpu_start_cnt;
static int test_cpu_shutdown_cnt;
static int test_start_counter_cnt;
static int test_stop_counter_cnt;
static int test_nop_cnt;
static int test_sleep_cnt;
static int test_wdg_cnt;
static int test_idle_start_cnt;
static int test_terminate_ctx_cnt;
static int test_idle_hook_cnt;
static int test_error_hook_cnt;
static int test_startup_hook_cnt;
static int test_shutdown_hook_cnt;
static int test_pre_hook_cnt;
static int test_post_hook_cnt;
static StatusType test_last_error;
static StatusType test_last_shutdown_error;
static AppModeType test_startup_mode;
static OsEE_bool test_exit_idle_on_sleep;
static OsEE_bool test_exit_idle_on_nop;
static int test_barrier_cb_cnt;

static void test_barrier_cb(void)
{
    ++test_barrier_cb_cnt;
}

OsEE_core_id osEE_test_get_curr_core_id(void)
{
    return test_core_id;
}

OsEE_reg osEE_test_begin_primitive(void)
{
    ++test_begin_prim_cnt;
    return (OsEE_reg)0U;
}

void osEE_test_end_primitive(OsEE_reg flags)
{
    (void)flags;
    ++test_end_prim_cnt;
}

void osEE_test_disable_irq(void)
{
    ++test_disable_irq_cnt;
}

void osEE_test_enable_irq(void)
{
    ++test_enable_irq_cnt;
}

OsEE_reg osEE_test_suspend_irq(void)
{
    ++test_suspend_irq_cnt;
    return (OsEE_reg)0U;
}

void osEE_test_resume_irq(OsEE_reg flags)
{
    (void)flags;
    ++test_resume_irq_cnt;
}

void osEE_test_set_ipl(TaskPrio virt_prio)
{
    (void)virt_prio;
    ++test_set_ipl_cnt;
}

OsEE_reg osEE_test_prepare_ipl(OsEE_reg flags, TaskPrio virt_prio)
{
    (void)virt_prio;
    ++test_prepare_ipl_cnt;
    return flags;
}

OsEE_bool osEE_cpu_startos(void)
{
    ++test_cpu_start_cnt;
    return test_cpu_start_ok;
}

FUNC(void, OS_CODE) osEE_hal_nop(void)
{
    ++test_nop_cnt;
    if (test_exit_idle_on_nop == OSEE_TRUE) {
        CCB.coreState = OS_STATE_SHUTDOWN;
        test_exit_idle_on_nop = OSEE_FALSE;
    }
}

FUNC(void, OS_CODE) osEE_hal_sleep(void)
{
    ++test_sleep_cnt;
    if (test_exit_idle_on_sleep == OSEE_TRUE) {
        CCB.coreState = OS_STATE_SHUTDOWN;
        test_exit_idle_on_sleep = OSEE_FALSE;
    }
}

FUNC(void, OS_CODE) osEE_cpu_shutdown(void)
{
    ++test_cpu_shutdown_cnt;
}

FUNC(void, OS_CODE) osEE_hal_start_hardware_counter(void)
{
    ++test_start_counter_cnt;
}

FUNC(void, OS_CODE) osEE_hal_stop_hardware_counter(void)
{
    ++test_stop_counter_cnt;
}

FUNC(void, OS_CODE) osEE_idle_wdg_feed(void)
{
    ++test_wdg_cnt;
}

void osEE_hal_save_ctx_and_restore_ctx(OsEE_TDB *p_to_tdb,
                                       OsEE_SCB *p_to_scb,
                                       OsEE_SCB *p_from_scb)
{
    (void)p_to_tdb;
    (void)p_to_scb;
    (void)p_from_scb;
}

void osEE_hal_restore_ctx(OsEE_TDB *p_to_tdb, OsEE_SCB *p_to_scb)
{
    (void)p_to_tdb;
    (void)p_to_scb;
}

void osEE_hal_save_ctx_and_ready2stacked(OsEE_TDB *p_to_tdb,
                                         OsEE_SCB *p_to_scb,
                                         OsEE_SCB *p_from_scb)
{
    (void)p_to_tdb;
    (void)p_to_scb;
    (void)p_from_scb;
    ++test_idle_start_cnt;
}

void osEE_hal_ready2stacked(OsEE_TDB *p_to_tdb, OsEE_SCB *p_to_scb)
{
    (void)p_to_tdb;
    (void)p_to_scb;
}

void osEE_hal_terminate_ctx(OsEE_SCB *p_term_scb, OsEE_kernel_cb kernel_cb)
{
    (void)p_term_scb;
    (void)kernel_cb;
    ++test_terminate_ctx_cnt;
    for (;;) {
    }
}

void ErrorHook(StatusType Error)
{
    ++test_error_hook_cnt;
    test_last_error = Error;
}

void StartupHook(void)
{
    ++test_startup_hook_cnt;
    test_startup_mode = GetActiveApplicationMode();
}

void ShutdownHook(StatusType Error)
{
    ++test_shutdown_hook_cnt;
    test_last_shutdown_error = Error;
}

void PreTaskHook(void)
{
    ++test_pre_hook_cnt;
}

void PostTaskHook(void)
{
    ++test_post_hook_cnt;
}

static void test_idle_hook(void)
{
    ++test_idle_hook_cnt;
}

static void test_task_body(void)
{
}

static void test_hal_reset(void)
{
    test_core_id = (OsEE_core_id)0U;
    test_cpu_start_ok = OSEE_TRUE;
    test_begin_prim_cnt = 0;
    test_end_prim_cnt = 0;
    test_disable_irq_cnt = 0;
    test_enable_irq_cnt = 0;
    test_suspend_irq_cnt = 0;
    test_resume_irq_cnt = 0;
    test_set_ipl_cnt = 0;
    test_prepare_ipl_cnt = 0;
    test_cpu_start_cnt = 0;
    test_cpu_shutdown_cnt = 0;
    test_start_counter_cnt = 0;
    test_stop_counter_cnt = 0;
    test_nop_cnt = 0;
    test_sleep_cnt = 0;
    test_wdg_cnt = 0;
    test_idle_start_cnt = 0;
    test_terminate_ctx_cnt = 0;
    test_idle_hook_cnt = 0;
    test_error_hook_cnt = 0;
    test_startup_hook_cnt = 0;
    test_shutdown_hook_cnt = 0;
    test_pre_hook_cnt = 0;
    test_post_hook_cnt = 0;
    test_last_error = E_OK;
    test_last_shutdown_error = E_OK;
    test_startup_mode = INVALID_APPMODE;
    test_exit_idle_on_sleep = OSEE_FALSE;
    test_exit_idle_on_nop = OSEE_FALSE;
    test_barrier_cb_cnt = 0;
}

static void test_prepare_fixture(void)
{
    MemSize i;

    test_hal_reset();
    (void)memset(&KDB, 0, sizeof(KDB));
    (void)memset(&CDB, 0, sizeof(CDB));
    (void)memset(&KCB, 0, sizeof(KCB));
    (void)memset(&CCB, 0, sizeof(CCB));
    (void)memset(test_tcbs, 0, sizeof(test_tcbs));
    (void)memset(test_tdbs, 0, sizeof(test_tdbs));
    (void)memset(test_sns, 0, sizeof(test_sns));
    (void)memset(&test_counter_cb, 0, sizeof(test_counter_cb));
    (void)memset(&test_counter_db, 0, sizeof(test_counter_db));
    (void)memset(&test_alarm_cb, 0, sizeof(test_alarm_cb));
    (void)memset(&test_alarm_db, 0, sizeof(test_alarm_db));
    (void)memset(&test_st_trigger_cb, 0, sizeof(test_st_trigger_cb));
    (void)memset(&test_st_trigger_db, 0, sizeof(test_st_trigger_db));
    (void)memset(&test_mcb, 0, sizeof(test_mcb));
    (void)memset(&test_mdb, 0, sizeof(test_mdb));
    (void)memset(test_trigger_infos, 0, sizeof(test_trigger_infos));
    (void)memset(test_auto_triggers, 0, sizeof(test_auto_triggers));
    (void)memset(test_auto_tdbs, 0, sizeof(test_auto_tdbs));

    for (i = 0U; i < TEST_TASK_COUNT; ++i) {
        test_tdbs[i].p_tcb = &test_tcbs[i];
        test_tdbs[i].tid = (TaskType)i;
        test_tdbs[i].task_func = test_task_body;
        test_tdbs[i].ready_prio = (TaskPrio)(i + 1U);
        test_tdbs[i].dispatch_prio = (TaskPrio)(i + 1U);
        test_tdbs[i].max_num_of_act = 2U;
        test_tdbs[i].task_type =
            (i == TEST_TASK_IDLE) ? OSEE_TASK_TYPE_IDLE : OSEE_TASK_TYPE_EXTENDED;
    }
    test_tdbs[TEST_TASK_IDLE].ready_prio = PRIO_IDLE;
    test_tdbs[TEST_TASK_IDLE].dispatch_prio = PRIO_IDLE;
    test_tdbs[TEST_TASK_IDLE].max_num_of_act = 1U;

    test_counter_db.p_counter_cb = &test_counter_cb;
    test_counter_db.info.maxallowedvalue = 1000U;
    test_counter_db.info.ticksperbase = 1U;
    test_counter_db.info.mincycle = 1U;

    test_alarm_db.super.p_trigger_cb = &test_alarm_cb.super;
    test_alarm_db.super.p_counter_db = &test_counter_db;
    test_alarm_db.super.type = OSEE_TRIGGER_ALARM;
    test_alarm_db.super.id = 0U;

    test_st_trigger_db.p_trigger_cb = &test_st_trigger_cb;
    test_st_trigger_db.p_counter_db = &test_counter_db;
    test_st_trigger_db.type = OSEE_TRIGGER_SCHEDULE_TABLE;
    test_st_trigger_db.id = 0U;

    test_mdb.p_mcb = &test_mcb;
    test_mdb.mtx_prio = 1U;
    test_mcb.p_next = NULL;
    test_mcb.prev_prio = 0U;
    test_mcb.locked = OSEE_TRUE;

    test_trigger_infos[0].p_trigger_db = &test_alarm_db.super;
    test_trigger_infos[0].increment = 5U;
    test_trigger_infos[0].cycle = 0U;
    test_trigger_infos[1].p_trigger_db = &test_st_trigger_db;
    test_trigger_infos[1].increment = 10U;
    test_trigger_infos[1].cycle = 0U;

    for (i = 0U; i < (MemSize)APP_MODE_NUM; ++i) {
        test_auto_triggers[i].p_trigger_ptr_array = &test_trigger_infos;
        test_auto_triggers[i].trigger_array_size = 0U;
        test_auto_tdbs[i].p_tdb_ptr_array = &test_auto_task_ptrs;
        test_auto_tdbs[i].tdb_array_size = 0U;
    }
    test_auto_triggers[0].trigger_array_size = 2U;
    test_auto_tdbs[0].tdb_array_size = 1U;

    CDB.p_ccb = &CCB;
    CDB.p_idle_task = &test_tdbs[TEST_TASK_IDLE];
    CDB.p_idle_hook = test_idle_hook;
    CDB.p_autostart_trigger_array = &test_auto_triggers;
    CDB.autostart_trigger_array_size = (MemSize)APP_MODE_NUM;
    CDB.p_autostart_tdb_array = &test_auto_tdbs;
    CDB.autostart_tdb_array_size = (MemSize)APP_MODE_NUM;

    KDB.p_kcb = &KCB;
    KDB.p_tdb_ptr_array = &test_tdb_ptrs;
    KDB.tdb_array_size = TEST_TASK_COUNT;
    KDB.p_sn_array = &test_sns;
    KDB.sn_array_size = TEST_SN_COUNT;
    KDB.p_res_ptr_array = &test_res_ptrs;
    KDB.res_array_size = 1U;
    KDB.p_counter_ptr_array = &test_counter_ptrs;
    KDB.counter_array_size = 1U;
#ifdef OSEE_HAS_ALARMS
    KDB.p_alarm_ptr_array = &test_alarm_ptrs;
    KDB.alarm_array_size = 1U;
#endif

    osEE_kernel_data_init();
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
    osEE_protection_init();
#endif
}

/*==============================================================================
 * I1: five-state machine and data initialization
 *============================================================================*/

static void test_i1_state_and_data_init(void)
{
    MemSize i;

    TEST_BEGIN("OS I1: data initialization and five-state flow");
    test_prepare_fixture();

    TEST_ASSERT_EQ(OS_STATE_INITIALIZED, KDB.osState);
    TEST_ASSERT_EQ(OS_STATE_INITIALIZED, CCB.coreState);
    TEST_ASSERT_EQ(OSEE_KERNEL_STOPPED, CCB.os_status);
    TEST_ASSERT_EQ(INVALID_APPMODE, CCB.app_mode);
    TEST_ASSERT_EQ(INVALID_APPMODE, GetActiveApplicationMode());
    TEST_ASSERT_EQ(OSEE_IDLE_CTX, CCB.os_context);
    TEST_ASSERT_EQ(OSEE_FALSE, CCB.idle_halt_enable);
    TEST_ASSERT(CCB.p_curr == &test_tdbs[TEST_TASK_IDLE]);
    TEST_ASSERT(CCB.p_cdb == &CDB);
    TEST_ASSERT(CCB.p_free_sn == &test_sns[0]);
    TEST_ASSERT(CCB.rq == NULL);
    TEST_ASSERT_EQ(0U, CCB.s_isr_all_cnt);
    TEST_ASSERT_EQ(0U, CCB.d_isr_all_cnt);

    TEST_ASSERT(KDB.initError == OSEE_FALSE);
    TEST_ASSERT_EQ(E_OK, KDB.initErrorCode);
    TEST_ASSERT(KDB.activeAppMode == INVALID_APPMODE);
    TEST_ASSERT_EQ(1U, KDB.ar_num_core_started);
    TEST_ASSERT_EQ(0x01U, KDB.ar_core_mask);
    TEST_ASSERT_EQ(0U, KDB.ar_shutdown_mask);
    TEST_ASSERT_EQ(1U, KDB.start_barrier_1.wait_mask);
    TEST_ASSERT_EQ(1U, KDB.start_barrier_2.wait_mask);
    TEST_ASSERT_EQ(1U, KDB.start_barrier_3.wait_mask);
    TEST_ASSERT_EQ(1U, KDB.shutdown_barrier.wait_mask);
    TEST_ASSERT_EQ(0U, KDB.start_barrier_1.enter_mask);
    TEST_ASSERT_EQ(0U, KDB.start_barrier_1.exit_mask);

    for (i = 0U; i < TEST_SN_COUNT; ++i) {
        if (i + 1U < TEST_SN_COUNT) {
            TEST_ASSERT(test_sns[i].p_next == &test_sns[i + 1U]);
        } else {
            TEST_ASSERT(test_sns[i].p_next == NULL);
        }
    }

    TEST_ASSERT_EQ(OSEE_TASK_RUNNING, test_tcbs[TEST_TASK_IDLE].status);
    TEST_ASSERT_EQ(PRIO_IDLE, test_tcbs[TEST_TASK_IDLE].current_prio);
    TEST_ASSERT_EQ(1U, test_tcbs[TEST_TASK_IDLE].current_num_of_act);
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, test_tcbs[0].status);
    TEST_ASSERT_EQ(0U, test_tcbs[0].current_num_of_act);
    TEST_ASSERT_EQ(1U, test_tdbs[0].ready_prio);
    TEST_ASSERT_EQ(OSEE_TASK_TYPE_IDLE, test_tdbs[TEST_TASK_IDLE].task_type);

    /* StartOS: INITIALIZED -> STARTING -> STARTED. */
    TEST_ASSERT_EQ(E_OK, StartOS((AppModeType)0U));
    TEST_ASSERT_EQ(OS_STATE_STARTED, KDB.osState);
    TEST_ASSERT_EQ(OS_STATE_STARTED, CCB.coreState);
    TEST_ASSERT_EQ(OSEE_KERNEL_STARTED, CCB.os_status);
    TEST_ASSERT_EQ(1, test_cpu_start_cnt);
    TEST_ASSERT_EQ(1, test_start_counter_cnt);
    TEST_ASSERT_EQ(1, test_idle_start_cnt);
    TEST_ASSERT_EQ(1, test_startup_hook_cnt);
    TEST_ASSERT_EQ(0, test_error_hook_cnt);
    TEST_ASSERT_EQ((AppModeType)0U, GetActiveApplicationMode());

    /* Started -> SHUTDOWN through ShutdownOS. */
    TEST_ASSERT_EQ(E_OK, ShutdownOS(E_OS_STATE));
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, KDB.osState);
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, CCB.coreState);
    TEST_ASSERT_EQ(OSEE_KERNEL_SHUTDOWN, CCB.os_status);
    TEST_ASSERT_EQ(1, test_cpu_shutdown_cnt);
    TEST_ASSERT_EQ(1, test_stop_counter_cnt);
    TEST_ASSERT_EQ(1, test_shutdown_hook_cnt);
    TEST_ASSERT_EQ(E_OS_STATE, test_last_shutdown_error);

    /* Illegal transition: StartOS from SHUTDOWN must not restart. */
    TEST_ASSERT_EQ(E_OS_STATE, StartOS((AppModeType)0U));
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, CCB.coreState);
    TEST_ASSERT_EQ(1, test_error_hook_cnt);
    TEST_ASSERT_EQ(E_OS_STATE, test_last_error);
}

/*==============================================================================
 * I2: StartOS barriers/autostart/StartupHook
 *============================================================================*/

static void test_i2_startos_autostart_and_hooks(void)
{
    ScheduleTableStatusType st_status = SCHEDULETABLE_STOPPED;

    TEST_BEGIN("OS I2: StartOS autostart, StartupHook and barrier");
    test_prepare_fixture();

    TEST_ASSERT_EQ(E_OK, StartOS((AppModeType)0U));
    TEST_ASSERT_EQ(1, test_startup_hook_cnt);
    TEST_ASSERT_EQ((AppModeType)0U, test_startup_mode);
    TEST_ASSERT_EQ(0, test_error_hook_cnt);

    /* Alarm autostart: alarm active with relative expiry counter+5. */
    TEST_ASSERT(test_alarm_cb.super.active == OSEE_TRUE);
    TEST_ASSERT_EQ(5U, test_alarm_cb.super.when);
    TEST_ASSERT(test_counter_cb.trigger_queue == &test_alarm_db.super);

    /* Schedule-table autostart: table running at requested offset. */
    TEST_ASSERT_EQ(E_OK, GetScheduleTableStatus((ScheduleTableType)0U,
                                                &st_status));
    TEST_ASSERT_EQ(SCHEDULETABLE_RUNNING, st_status);

    /* Task autostart: task0 ready/active and in the ready queue. */
    TEST_ASSERT_EQ(OSEE_TASK_READY, test_tcbs[0].status);
    TEST_ASSERT_EQ(1U, test_tcbs[0].current_num_of_act);
    TEST_ASSERT(CCB.rq != NULL);
    TEST_ASSERT(CCB.rq->p_tdb == &test_tdbs[0]);

    /* Barrier bitmap init and release path: wait for every core bit. */
    {
        OsEE_barrier_t barrier;

        osEE_barrier_init(&barrier, (CoreNumType)3U);
        TEST_ASSERT_EQ(0x07U, barrier.wait_mask);
        TEST_ASSERT_EQ(0U, barrier.enter_mask);
        TEST_ASSERT_EQ(0U, barrier.exit_mask);
        TEST_ASSERT(barrier.p_synch_cb == NULL);

        barrier.p_synch_cb = test_barrier_cb;
        barrier.enter_mask = (CoreMaskType)0x06U;
        test_barrier_cb_cnt = 0;
        osEE_sync_cores(&barrier);
        TEST_ASSERT_EQ(1, test_barrier_cb_cnt);
        TEST_ASSERT_EQ(0U, barrier.enter_mask);
        TEST_ASSERT_EQ(0x06U, barrier.exit_mask);

        /* Reuse the same barrier storage for another round. */
        barrier.enter_mask = (CoreMaskType)0x06U;
        test_barrier_cb_cnt = 0;
        osEE_sync_cores(&barrier);
        TEST_ASSERT_EQ(1, test_barrier_cb_cnt);
        TEST_ASSERT_EQ(0U, barrier.enter_mask);
        TEST_ASSERT_EQ(0x06U, barrier.exit_mask);

        KDB.start_barrier_1.p_synch_cb = NULL;
        osEE_sync_cores(&KDB.start_barrier_1);
        TEST_ASSERT_EQ(0U, KDB.start_barrier_1.enter_mask);
        TEST_ASSERT_EQ(0U, KDB.start_barrier_1.exit_mask);
    }
}

static void test_i2_start_checks_failure(void)
{
    TEST_BEGIN("OS I2: StartOS checks failure forces shutdown");
    test_prepare_fixture();
    (void)memset(&test_sdb, 0, sizeof(test_sdb));
    test_tdbs[0].hdb.p_sdb = &test_sdb;
    test_tdbs[0].hdb.p_scb = NULL;

    TEST_ASSERT_EQ(E_OS_INIT_FAILED, StartOS((AppModeType)0U));
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, KDB.osState);
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, CCB.coreState);
    TEST_ASSERT(KDB.initError == OSEE_TRUE);
    TEST_ASSERT_EQ(E_OS_INIT_FAILED, KDB.initErrorCode);
    TEST_ASSERT_EQ(1, test_error_hook_cnt);
    TEST_ASSERT_EQ(E_OS_INIT_FAILED, test_last_error);
    TEST_ASSERT_EQ(1, test_shutdown_hook_cnt);
    TEST_ASSERT_EQ(1, test_cpu_shutdown_cnt);
}

static void test_i2_cpu_start_failure(void)
{
    TEST_BEGIN("OS I2: CPU start failure forces shutdown");
    test_prepare_fixture();
    test_cpu_start_ok = OSEE_FALSE;

    TEST_ASSERT_EQ(E_OS_SYS_INIT, StartOS((AppModeType)0U));
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, KDB.osState);
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, CCB.coreState);
    TEST_ASSERT_EQ(0, test_startup_hook_cnt);
    TEST_ASSERT_EQ(1, test_error_hook_cnt);
    TEST_ASSERT_EQ(E_OS_SYS_INIT, test_last_error);
    TEST_ASSERT_EQ(1, test_cpu_shutdown_cnt);
}

/*==============================================================================
 * I3: Shutdown cleanup, hooks and error paths
 *============================================================================*/

static void test_i3_shutdown_cleanup(void)
{
    ScheduleTableStatusType st_status = SCHEDULETABLE_RUNNING;

    TEST_BEGIN("OS I3: ShutdownOS ordered cleanup and hook");
    test_prepare_fixture();
    TEST_ASSERT_EQ(E_OK, StartOS((AppModeType)0U));

    /* Leave active runtime state to verify cleanup. */
    test_tcbs[0].status = OSEE_TASK_RUNNING;
    test_tcbs[0].current_num_of_act = 2U;
    test_tcbs[0].p_first_mtx = &test_mdb;
    test_counter_cb.trigger_queue = &test_alarm_db.super;
    test_alarm_cb.super.active = OSEE_TRUE;
    test_mcb.locked = OSEE_TRUE;
    TEST_ASSERT_EQ(E_OK, GetSpinlock((SpinlockIdType)0U));
#if (defined(OSEE_HAS_SPINLOCKS))
    TEST_ASSERT(osEE_spinlock_get_owner((SpinlockIdType)0U) != 0xFFFFU);
#endif

    TEST_ASSERT_EQ(E_OK, ShutdownOS((StatusType)7));
    TEST_ASSERT_EQ(1, test_stop_counter_cnt);
    TEST_ASSERT_EQ(1, test_shutdown_hook_cnt);
    TEST_ASSERT_EQ((StatusType)7, test_last_shutdown_error);
    TEST_ASSERT_EQ(1, test_cpu_shutdown_cnt);

    TEST_ASSERT(test_alarm_cb.super.active == OSEE_FALSE);
    TEST_ASSERT(test_counter_cb.trigger_queue == NULL);
    TEST_ASSERT_EQ(E_OK, GetScheduleTableStatus((ScheduleTableType)0U,
                                                &st_status));
    TEST_ASSERT_EQ(SCHEDULETABLE_STOPPED, st_status);
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, test_tcbs[0].status);
    TEST_ASSERT_EQ(0U, test_tcbs[0].current_num_of_act);
    TEST_ASSERT(test_tcbs[0].p_first_mtx == NULL);
    TEST_ASSERT(CCB.p_curr == &test_tdbs[TEST_TASK_IDLE]);
    TEST_ASSERT(CCB.rq == NULL);
    TEST_ASSERT(test_mcb.locked == OSEE_FALSE);
    TEST_ASSERT(test_mcb.p_next == NULL);
#if (defined(OSEE_HAS_SPINLOCKS))
    TEST_ASSERT_EQ(0xFFFFFFFFUL, osEE_spinlock_get_owner((SpinlockIdType)0U));
#endif
    TEST_ASSERT_EQ(0U, KDB.ar_shutdown_mask);
}

static void test_i3_shutdown_invalid_state(void)
{
    TEST_BEGIN("OS I3: ShutdownOS invalid state reports E_OS_STATE");
    test_prepare_fixture();

    TEST_ASSERT_EQ(E_OS_STATE, ShutdownOS(E_OS_STATE));
    TEST_ASSERT_EQ(0, test_shutdown_hook_cnt);
    TEST_ASSERT_EQ(0, test_cpu_shutdown_cnt);
    TEST_ASSERT_EQ(1, test_error_hook_cnt);
    TEST_ASSERT_EQ(E_OS_STATE, test_last_error);
    TEST_ASSERT_EQ(OS_STATE_INITIALIZED, CCB.coreState);
}

/*==============================================================================
 * I4: ControlIdle and application mode resolution
 *============================================================================*/

static void test_i4_control_idle_and_loop(void)
{
    TEST_BEGIN("OS I4: ControlIdle modes and idle loop");
    test_prepare_fixture();
    TEST_ASSERT_EQ(E_OK, StartOS((AppModeType)0U));

    CCB.os_context = OSEE_TASK_CTX;
    TEST_ASSERT_EQ(E_OK, ControlIdle(IDLE_CPU_HALT));
    TEST_ASSERT(CCB.idle_halt_enable == OSEE_TRUE);
    TEST_ASSERT_EQ(E_OK, ControlIdle(IDLE_NO_HALT));
    TEST_ASSERT(CCB.idle_halt_enable == OSEE_FALSE);

    TEST_ASSERT_EQ(E_OS_VALUE, ControlIdle((IdleModeType)9));
    TEST_ASSERT_EQ(1, test_error_hook_cnt);
    TEST_ASSERT_EQ(E_OS_VALUE, test_last_error);

    CCB.os_context = OSEE_IDLE_CTX;
    TEST_ASSERT_EQ(E_OS_CALLEVEL, ControlIdle(IDLE_CPU_HALT));
    TEST_ASSERT_EQ(E_OS_CALLEVEL, test_last_error);

    /* Idle loop with low-power sleep enabled. */
    CCB.coreState = OS_STATE_STARTED;
    CCB.rq = NULL;
    CCB.p_curr = &test_tdbs[TEST_TASK_IDLE];
    CCB.p_stk_sn = NULL;
    CCB.p_free_sn = &test_sns[0];
    test_exit_idle_on_sleep = OSEE_TRUE;
    CCB.idle_halt_enable = OSEE_TRUE;
    test_sleep_cnt = 0;
    test_nop_cnt = 0;
    test_wdg_cnt = 0;
    osEE_idle_task_func();
    TEST_ASSERT_EQ(1, test_sleep_cnt);
    TEST_ASSERT_EQ(0, test_nop_cnt);
    TEST_ASSERT_EQ(1, test_wdg_cnt);

    /* Idle loop with IDLE_NO_HALT uses NOP path. */
    CCB.coreState = OS_STATE_STARTED;
    CCB.rq = NULL;
    CCB.p_curr = &test_tdbs[TEST_TASK_IDLE];
    CCB.p_stk_sn = NULL;
    CCB.p_free_sn = &test_sns[0];
    test_exit_idle_on_nop = OSEE_TRUE;
    CCB.idle_halt_enable = OSEE_FALSE;
    test_sleep_cnt = 0;
    test_nop_cnt = 0;
    test_wdg_cnt = 0;
    osEE_idle_task_func();
    TEST_ASSERT_EQ(0, test_sleep_cnt);
    TEST_ASSERT_EQ(1, test_nop_cnt);
    TEST_ASSERT_EQ(1, test_wdg_cnt);
}

static void test_i4_mode_resolution(void)
{
    TEST_BEGIN("OS I4: application mode resolution rules");
    test_prepare_fixture();

    /* First resolution with DONOTCARE falls back to OSDEFAULTAPPMODE. */
    test_tdbs[0].task_type = OSEE_TASK_TYPE_EXTENDED;
    osEE_StartOS_get_real_mode(DONOTCARE);
    TEST_ASSERT_EQ((AppModeType)OSDEFAULTAPPMODE, KDB.activeAppMode);
    TEST_ASSERT_EQ((AppModeType)OSDEFAULTAPPMODE, CCB.app_mode);

    /* DONOTCARE inherits current active mode. */
    KDB.activeAppMode = (AppModeType)2U;
    CCB.app_mode = INVALID_APPMODE;
    osEE_StartOS_get_real_mode(DONOTCARE);
    TEST_ASSERT_EQ((AppModeType)2U, KDB.activeAppMode);
    TEST_ASSERT_EQ((AppModeType)2U, CCB.app_mode);

    /* Invalid mode triggers ErrorHook E_OS_VALUE and sets initError. */
    KDB.initError = OSEE_FALSE;
    KDB.initErrorCode = E_OK;
    osEE_StartOS_get_real_mode((AppModeType)APP_MODE_NUM);
    TEST_ASSERT(KDB.initError == OSEE_TRUE);
    TEST_ASSERT_EQ(E_OS_VALUE, KDB.initErrorCode);
    TEST_ASSERT_EQ(E_OS_VALUE, test_last_error);
    TEST_ASSERT_EQ(1, test_error_hook_cnt);

    /* Startup with a valid non-default mode yields it to StartupHook. */
    test_prepare_fixture();
    TEST_ASSERT_EQ(E_OK, StartOS((AppModeType)2U));
    TEST_ASSERT_EQ((AppModeType)2U, GetActiveApplicationMode());
    TEST_ASSERT_EQ((AppModeType)2U, test_startup_mode);

    /* Startup with invalid mode shuts down instead of running. */
    test_prepare_fixture();
    TEST_ASSERT_EQ(E_OS_VALUE, StartOS((AppModeType)APP_MODE_NUM));
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, KDB.osState);
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, CCB.coreState);
    TEST_ASSERT_EQ(1, test_shutdown_hook_cnt);
    TEST_ASSERT_EQ(0, test_startup_hook_cnt);
    TEST_ASSERT_EQ(1, test_error_hook_cnt);
}

void run_os_startup_tests(void)
{
    test_i1_state_and_data_init();
    test_i2_startos_autostart_and_hooks();
    test_i2_start_checks_failure();
    test_i2_cpu_start_failure();
    test_i3_shutdown_cleanup();
    test_i3_shutdown_invalid_state();
    test_i4_control_idle_and_loop();
    test_i4_mode_resolution();
}
