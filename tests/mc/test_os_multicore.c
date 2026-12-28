/**
 * @file    test_os_multicore.c
 * @brief   Host multicore OS tests: KCB/KDB/CCB, StartCore, RPC, action queue,
 *          barriers, random locks and ShutdownAllCores.
 */

#include "test_framework.h"

#include "ee_internal.h"
#include "ee_os_start_and_down_kernel.h"
#include "ee_oo_multicore.h"
#include "ee_oo_rpc.h"

#include <string.h>

int Test_Total;
int Test_Failed;

/*==============================================================================
 * Global descriptors and fixtures.
 *============================================================================*/

#define MC_CORE_COUNT       3U
#define MC_TASK_COUNT       6U
#define MC_IDLE_BASE        3U
#define MC_SN_COUNT         24U

OsEE_KDB KDB;
OsEE_KCB KCB;
OsEE_CDB osEE_cdb_array[MC_CORE_COUNT];

static OsEE_CCB test_ccbs[MC_CORE_COUNT];
static OsEE_TCB test_tcbs[MC_TASK_COUNT];
static OsEE_TDB test_tdbs[MC_TASK_COUNT];
static OsEE_TDB * const test_tdb_ptrs[MC_TASK_COUNT] = {
    &test_tdbs[0], &test_tdbs[1], &test_tdbs[2],
    &test_tdbs[3], &test_tdbs[4], &test_tdbs[5]
};
static OsEE_SN test_sns[MC_SN_COUNT];

/*==============================================================================
 * HAL / hook stubs and observation counters.
 *============================================================================*/

static OsEE_core_id test_core_id;
static OsEE_bool test_start_ok[MC_CORE_COUNT];
static int test_start_core_cnt[MC_CORE_COUNT];
static int test_signal_core_cnt[MC_CORE_COUNT];
static int test_signal_rpc_cnt[MC_CORE_COUNT];
static int test_signal_shutdown_cnt[MC_CORE_COUNT];
static int test_signal_broadcast_cnt;
static int test_mc_shutdown_cnt;
static int test_hw_start_cnt;
static int test_cpu_shutdown_cnt;
static int test_begin_prim_cnt;
static int test_end_prim_cnt;
static int test_disable_irq_cnt;
static int test_enable_irq_cnt;
static int test_error_hook_cnt;
static int test_startup_hook_cnt;
static int test_shutdown_hook_cnt;
static StatusType test_last_error;
static StatusType test_last_shutdown_error;

static void test_task_body(void)
{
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
    return (OsEE_reg)0U;
}

void osEE_test_resume_irq(OsEE_reg flags)
{
    (void)flags;
}

void osEE_test_set_ipl(TaskPrio virt_prio)
{
    (void)virt_prio;
}

OsEE_reg osEE_test_prepare_ipl(OsEE_reg flags, TaskPrio virt_prio)
{
    (void)virt_prio;
    return flags;
}

OsEE_bool osEE_hal_start_core(CoreIdType core_id)
{
    if (core_id < (CoreIdType)MC_CORE_COUNT) {
        ++test_start_core_cnt[core_id];
        return test_start_ok[core_id];
    }
    return OSEE_FALSE;
}

void osEE_hal_signal_core(CoreIdType core_id)
{
    if (core_id < (CoreIdType)MC_CORE_COUNT) {
        ++test_signal_core_cnt[core_id];
    }
}

void osEE_hal_signal_broadcast(void)
{
    ++test_signal_broadcast_cnt;
}

void osEE_hal_signal_core_rpc(CoreIdType core_id)
{
    if (core_id < (CoreIdType)MC_CORE_COUNT) {
        ++test_signal_rpc_cnt[core_id];
    }
}

void osEE_hal_signal_core_shutdown_os(CoreIdType core_id)
{
    if (core_id < (CoreIdType)MC_CORE_COUNT) {
        ++test_signal_shutdown_cnt[core_id];
    }
}

void osEE_hal_signal_core_terminate_app(CoreIdType core_id)
{
    (void)core_id;
}

void osEE_mc_hal_shutdown(void)
{
    ++test_mc_shutdown_cnt;
}

FUNC(OsEE_bool, OS_CODE) osEE_cpu_startos(void)
{
    return OSEE_TRUE;
}

FUNC(void, OS_CODE) osEE_hal_nop(void)
{
}

FUNC(void, OS_CODE) osEE_hal_sleep(void)
{
}

FUNC(void, OS_CODE) osEE_cpu_shutdown(void)
{
    ++test_cpu_shutdown_cnt;
}

FUNC(void, OS_CODE) osEE_hal_start_hardware_counter(void)
{
    ++test_hw_start_cnt;
}

FUNC(void, OS_CODE) osEE_hal_stop_hardware_counter(void)
{
}

FUNC(void, OS_CODE) osEE_idle_wdg_feed(void)
{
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
}

void ShutdownHook(StatusType Error)
{
    ++test_shutdown_hook_cnt;
    test_last_shutdown_error = Error;
}

static void test_hal_reset(void)
{
    OsEE_core_id core;

    test_core_id = (OsEE_core_id)0U;
    test_signal_broadcast_cnt = 0;
    test_mc_shutdown_cnt = 0;
    test_hw_start_cnt = 0;
    test_cpu_shutdown_cnt = 0;
    test_begin_prim_cnt = 0;
    test_end_prim_cnt = 0;
    test_disable_irq_cnt = 0;
    test_enable_irq_cnt = 0;
    test_error_hook_cnt = 0;
    test_startup_hook_cnt = 0;
    test_shutdown_hook_cnt = 0;
    test_last_error = E_OK;
    test_last_shutdown_error = E_OK;
    for (core = 0U; core < (OsEE_core_id)MC_CORE_COUNT; ++core) {
        test_start_ok[core] = OSEE_TRUE;
        test_start_core_cnt[core] = 0;
        test_signal_core_cnt[core] = 0;
        test_signal_rpc_cnt[core] = 0;
        test_signal_shutdown_cnt[core] = 0;
    }
}

static void test_prepare_fixture(void)
{
    MemSize i;
    CoreIdType core;

    test_hal_reset();
    (void)memset(&KDB, 0, sizeof(KDB));
    (void)memset(&KCB, 0, sizeof(KCB));
    (void)memset(osEE_cdb_array, 0, sizeof(osEE_cdb_array));
    (void)memset(test_ccbs, 0, sizeof(test_ccbs));
    (void)memset(test_tcbs, 0, sizeof(test_tcbs));
    (void)memset(test_tdbs, 0, sizeof(test_tdbs));
    (void)memset(test_sns, 0, sizeof(test_sns));

    for (core = 0U; core < (CoreIdType)MC_CORE_COUNT; ++core) {
        osEE_cdb_array[core].p_ccb = &test_ccbs[core];
        osEE_cdb_array[core].core_id = core;
        osEE_cdb_array[core].p_idle_task =
            &test_tdbs[MC_IDLE_BASE + (MemSize)core];
        test_ccbs[core].p_cdb = &osEE_cdb_array[core];
        test_ccbs[core].core_id = core;
        test_ccbs[core].is_autosar_core = TRUE;
        test_ccbs[core].p_free_sn =
            &test_sns[(MemSize)core * 8U];
        test_sns[(MemSize)core * 8U].p_next = NULL;
        KDB.p_ccb_table[core] = &test_ccbs[core];
    }

    for (i = 0U; i < (MemSize)MC_TASK_COUNT; ++i) {
        OsEE_TDB *p_tdb = &test_tdbs[i];
        OsEE_TCB *p_tcb = &test_tcbs[i];

        p_tdb->p_tcb = p_tcb;
        p_tdb->tid = (TaskType)i;
        p_tdb->task_func = test_task_body;
        p_tdb->ready_prio = (TaskPrio)(i + 1U);
        p_tdb->dispatch_prio = (TaskPrio)(i + 1U);
        p_tdb->max_num_of_act = 2U;
        if (i < (MemSize)MC_IDLE_BASE) {
            p_tdb->task_type = OSEE_TASK_TYPE_EXTENDED;
            p_tdb->orig_core_id = (CoreIdType)i;
        } else {
            p_tdb->task_type = OSEE_TASK_TYPE_IDLE;
            p_tdb->orig_core_id =
                (CoreIdType)(i - (MemSize)MC_IDLE_BASE);
            p_tdb->ready_prio = PRIO_IDLE;
            p_tdb->dispatch_prio = PRIO_IDLE;
            p_tdb->max_num_of_act = 1U;
        }
    }

    KDB.p_kcb = &KCB;
    KDB.p_tdb_ptr_array = &test_tdb_ptrs;
    KDB.tdb_array_size = MC_TASK_COUNT;
    KDB.p_sn_array = &test_sns;
    KDB.sn_array_size = MC_SN_COUNT;
    KDB.core_num = (CoreNumType)MC_CORE_COUNT;

    osEE_kernel_data_init();
    for (core = 1U; core < (CoreIdType)MC_CORE_COUNT; ++core) {
        test_core_id = (OsEE_core_id)core;
        osEE_kernel_data_init_core(core);
    }
    test_core_id = (OsEE_core_id)0U;
}

/*==============================================================================
 * Tests.
 *============================================================================*/

static void test_types_and_initialization(void)
{
    CoreIdType core;

    TEST_BEGIN("MC1: types, KDB/KCB binding and per-core initialization");
    test_prepare_fixture();

    TEST_ASSERT_EQ(4U, sizeof(CoreMaskType));
    TEST_ASSERT_EQ(0U, OS_CORE_ID_0);
    TEST_ASSERT_EQ(0U, OS_CORE_ID_MASTER);
    TEST_ASSERT(OS_CORE_MAX_NUM >= 4U);
    TEST_ASSERT_EQ(MC_CORE_COUNT, KDB.core_num);
    TEST_ASSERT(KDB.p_kcb == &KCB);
    TEST_ASSERT_EQ(OS_STATE_INITIALIZED, KDB.osState);
    TEST_ASSERT_EQ(0x01U, KDB.ar_core_mask);
    TEST_ASSERT_EQ(0x01U, KCB.ar_core_mask);
    TEST_ASSERT_EQ(1U, KDB.ar_num_core_started);
    TEST_ASSERT_EQ(1U, KCB.ar_num_core_started);
    TEST_ASSERT_EQ(0U, KCB.not_ar_core_mask);
    TEST_ASSERT_EQ(0U, KCB.ar_shutdown_mask);
    TEST_ASSERT_EQ(0U, KDB.start_barrier_1.enter_mask);
    TEST_ASSERT_EQ(0x07U, KDB.start_barrier_1.wait_mask);
    TEST_ASSERT_EQ(0x07U, KDB.start_barrier_2.wait_mask);
    TEST_ASSERT_EQ(0x07U, KDB.start_barrier_3.wait_mask);
    TEST_ASSERT_EQ(0x07U, KDB.shutdown_barrier.wait_mask);
    TEST_ASSERT(KDB.start_barrier_2.p_synch_cb != NULL);
    TEST_ASSERT(KDB.start_barrier_3.p_synch_cb != NULL);

    for (core = 0U; core < (CoreIdType)MC_CORE_COUNT; ++core) {
        OsEE_CCB *p_ccb = KDB.p_ccb_table[core];

        TEST_ASSERT(p_ccb == &test_ccbs[core]);
        TEST_ASSERT(p_ccb->p_cdb == &osEE_cdb_array[core]);
        TEST_ASSERT_EQ(core, p_ccb->core_id);
        TEST_ASSERT_EQ(core, osEE_cdb_array[core].core_id);
        TEST_ASSERT_EQ(OS_STATE_INITIALIZED, p_ccb->coreState);
        TEST_ASSERT_EQ(OSEE_KERNEL_STOPPED, p_ccb->os_status);
        TEST_ASSERT(p_ccb->is_autosar_core == TRUE);
        TEST_ASSERT(p_ccb->p_curr == &test_tdbs[MC_IDLE_BASE + core]);
        TEST_ASSERT_EQ(0U, p_ccb->rpc_queue.count);
        TEST_ASSERT_EQ(0U, p_ccb->action_async_queue.count);
        TEST_ASSERT(osEE_get_core(core) == &osEE_cdb_array[core]);
        TEST_ASSERT(osEE_get_ccb(core) == p_ccb);
    }
    TEST_ASSERT(osEE_get_core(MC_CORE_COUNT) == NULL);
    TEST_ASSERT(osEE_get_ccb(MC_CORE_COUNT) == NULL);
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, test_tcbs[0].status);
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, test_tcbs[1].status);
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, test_tcbs[2].status);
    TEST_ASSERT_EQ(OSEE_TASK_RUNNING, test_tcbs[3].status);
    TEST_ASSERT_EQ(OSEE_TASK_RUNNING, test_tcbs[4].status);
    TEST_ASSERT_EQ(OSEE_TASK_RUNNING, test_tcbs[5].status);
}

static void test_start_core_api(void)
{
    StatusType status = E_NOT_OK;

    TEST_BEGIN("MC2: StartCore / StartNonAutosarCore / activated count");
    test_prepare_fixture();

    TEST_ASSERT_EQ(E_OS_ID, StartCore((CoreIdType)MC_CORE_COUNT, &status));
    TEST_ASSERT_EQ(E_OS_ID, status);
    TEST_ASSERT_EQ(E_OS_ID, StartCoreSingle((CoreIdType)MC_CORE_COUNT));

    test_core_id = (OsEE_core_id)1U;
    TEST_ASSERT_EQ(E_OS_ACCESS, StartCore((CoreIdType)2U, &status));
    TEST_ASSERT_EQ(E_OS_ACCESS, status);
    TEST_ASSERT_EQ(E_OS_ACCESS, StartNonAutosarCore((CoreIdType)2U));
    test_core_id = (OsEE_core_id)0U;

    TEST_ASSERT_EQ(E_OK, StartCore((CoreIdType)1U, &status));
    TEST_ASSERT_EQ(E_OK, status);
    TEST_ASSERT_EQ(1, test_start_core_cnt[1]);
    TEST_ASSERT_EQ(0x03U, KDB.ar_core_mask);
    TEST_ASSERT_EQ(0x03U, KCB.ar_core_mask);
    TEST_ASSERT_EQ(2U, KDB.ar_num_core_started);
    TEST_ASSERT_EQ(2U, KCB.ar_num_core_started);
    TEST_ASSERT_EQ(OSEE_CORE_STARTED, osEE_multicore_get_state((CoreIdType)1U));
    TEST_ASSERT_EQ(2U, GetNumberOfActivatedCores());
    TEST_ASSERT_EQ(E_OS_STATE, StartCore((CoreIdType)1U, &status));
    TEST_ASSERT_EQ(E_OS_STATE, status);

    TEST_ASSERT_EQ(E_OK, StartNonAutosarCore((CoreIdType)2U));
    TEST_ASSERT_EQ(0x04U, KCB.not_ar_core_mask);
    TEST_ASSERT_EQ(2U, KCB.ar_num_core_started);
    TEST_ASSERT_EQ(2U, KDB.ar_num_core_started);
    TEST_ASSERT(test_ccbs[2].is_autosar_core == FALSE);
    TEST_ASSERT_EQ(OSEE_CORE_STARTED, osEE_multicore_get_state((CoreIdType)2U));
    TEST_ASSERT_EQ(E_OS_STATE, StartNonAutosarCore((CoreIdType)2U));
    TEST_ASSERT_EQ(E_OS_STATE, StartCore((CoreIdType)2U, &status));
    TEST_ASSERT_EQ(E_OS_STATE, StartNonAutosarCore((CoreIdType)1U));

    /* Hardware start failure keeps state and masks untouched. */
    test_prepare_fixture();
    test_start_ok[1] = OSEE_FALSE;
    TEST_ASSERT_EQ(E_OS_CORE, StartCore((CoreIdType)1U, &status));
    TEST_ASSERT_EQ(E_OS_CORE, status);
    TEST_ASSERT_EQ(0x01U, KCB.ar_core_mask);
    TEST_ASSERT_EQ(1U, KCB.ar_num_core_started);
    TEST_ASSERT_EQ(OSEE_CORE_OFF, osEE_multicore_get_state((CoreIdType)1U));

    test_start_ok[2] = OSEE_FALSE;
    TEST_ASSERT_EQ(E_OS_CORE, StartNonAutosarCore((CoreIdType)2U));
    TEST_ASSERT_EQ(0U, KCB.not_ar_core_mask);
    TEST_ASSERT_EQ(OSEE_CORE_OFF, osEE_multicore_get_state((CoreIdType)2U));
}

static void test_rpc_request_and_handler(void)
{
    StatusType status;
    const OsEE_RpcRequestType *p_last;
    uint8_t i;

    TEST_BEGIN("MC3: RPC whitelist, queueing, activation and service results");
    test_prepare_fixture();

    TEST_ASSERT_EQ(E_OS_ID, osEE_rpc_request((CoreIdType)MC_CORE_COUNT,
                                             RPC_SVC_ACTIVATE_TASK, 0U, 0U));
    TEST_ASSERT_EQ(E_OS_VALUE,
                   osEE_rpc_request((CoreIdType)1U,
                                    (OsEE_RpcServiceType)RPC_SVC_MAX,
                                    0U, 0U));

    /* Cross-core ActivateTask returns pending and enqueues on target core. */
    test_core_id = (OsEE_core_id)0U;
    status = ActivateTask((TaskType)1U);
    TEST_ASSERT_EQ(E_OS_SYS_RPC_REQUEST_PENDING, status);
    TEST_ASSERT_EQ(0, test_error_hook_cnt);
    TEST_ASSERT_EQ(1U, osEE_rpc_get_pending((CoreIdType)1U));
    TEST_ASSERT_EQ(1, test_signal_rpc_cnt[1]);
    TEST_ASSERT(test_tcbs[1].current_num_of_act == 0U);

    /* Target core consumes the RPC at its next safe point. */
    test_core_id = (OsEE_core_id)1U;
    osEE_rpc_handler(&test_ccbs[1]);
    TEST_ASSERT_EQ(0U, osEE_rpc_get_pending((CoreIdType)1U));
    TEST_ASSERT_EQ(1U, test_tcbs[1].current_num_of_act);
    TEST_ASSERT_EQ(OSEE_TASK_READY, test_tcbs[1].status);
    TEST_ASSERT(test_ccbs[1].rq != NULL);
    TEST_ASSERT(test_ccbs[1].rq->p_tdb == &test_tdbs[1]);
    p_last = osEE_rpc_get_last_completed((CoreIdType)1U);
    TEST_ASSERT(p_last != NULL);
    TEST_ASSERT_EQ(RPC_SVC_ACTIVATE_TASK, p_last->service);
    TEST_ASSERT_EQ(E_OK, p_last->result);
    TEST_ASSERT(p_last->completed == TRUE);

    /* SetEvent RPC on a waiting extended task wakes it. */
    test_prepare_fixture();
    test_ccbs[0].p_curr = &test_tdbs[0];
    test_tcbs[1].status = OSEE_TASK_WAITING;
    test_tcbs[1].wait_mask = (EventMaskType)0x05U;
    test_tcbs[1].event_mask = 0U;
    test_core_id = (OsEE_core_id)0U;
    status = SetEvent((TaskType)1U, (EventMaskType)0x01U);
    TEST_ASSERT_EQ(E_OS_SYS_RPC_REQUEST_PENDING, status);
    test_core_id = (OsEE_core_id)1U;
    osEE_rpc_handler();
    TEST_ASSERT_EQ(0x01U, test_tcbs[1].event_mask);
    TEST_ASSERT_EQ(OSEE_TASK_READY_STACKED, test_tcbs[1].status);
    TEST_ASSERT(test_ccbs[1].rq != NULL);
    p_last = osEE_rpc_get_last_completed((CoreIdType)1U);
    TEST_ASSERT(p_last != NULL);
    TEST_ASSERT_EQ(RPC_SVC_SET_EVENT, p_last->service);
    TEST_ASSERT_EQ(E_OK, p_last->result);

    /* ClearEvent RPC clears the target event mask. */
    TEST_ASSERT_EQ(E_OS_SYS_RPC_REQUEST_PENDING,
                   osEE_rpc_request((CoreIdType)1U, RPC_SVC_CLEAR_EVENT,
                                    (uint32_t)1U, (uint32_t)0x01U));
    osEE_rpc_handler(&test_ccbs[1]);
    TEST_ASSERT_EQ(0U, test_tcbs[1].event_mask);
    p_last = osEE_rpc_get_last_completed((CoreIdType)1U);
    TEST_ASSERT(p_last != NULL);
    TEST_ASSERT_EQ(RPC_SVC_CLEAR_EVENT, p_last->service);
    TEST_ASSERT_EQ(E_OK, p_last->result);

    /* GetTaskState RPC reports the state through result/out_value. */
    test_prepare_fixture();
    test_tcbs[1].status = OSEE_TASK_WAITING;
    TEST_ASSERT_EQ(E_OS_SYS_RPC_REQUEST_PENDING,
                   osEE_rpc_request((CoreIdType)1U, RPC_SVC_GET_TASK_STATE,
                                    (uint32_t)1U, 0U));
    test_core_id = (OsEE_core_id)1U;
    osEE_rpc_handler(&test_ccbs[1]);
    p_last = osEE_rpc_get_last_completed((CoreIdType)1U);
    TEST_ASSERT(p_last != NULL);
    TEST_ASSERT_EQ(RPC_SVC_GET_TASK_STATE, p_last->service);
    TEST_ASSERT_EQ(E_OK, p_last->result);
    TEST_ASSERT_EQ(WAITING, p_last->out_value);

    /* TerminateTask RPC resets activation state. */
    TEST_ASSERT_EQ(E_OS_SYS_RPC_REQUEST_PENDING,
                   osEE_rpc_request((CoreIdType)1U, RPC_SVC_TERMINATE_TASK,
                                    (uint32_t)1U, 0U));
    osEE_rpc_handler(&test_ccbs[1]);
    TEST_ASSERT_EQ(0U, test_tcbs[1].current_num_of_act);
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, test_tcbs[1].status);
    p_last = osEE_rpc_get_last_completed((CoreIdType)1U);
    TEST_ASSERT(p_last != NULL);
    TEST_ASSERT_EQ(RPC_SVC_TERMINATE_TASK, p_last->service);
    TEST_ASSERT_EQ(E_OK, p_last->result);

    /* Queue full returns E_OS_CORE and async wrapper returns E_OK. */
    test_prepare_fixture();
    for (i = 0U; i < (uint8_t)OS_RPC_QUEUE_DEPTH; ++i) {
        TEST_ASSERT_EQ(E_OS_SYS_RPC_REQUEST_PENDING,
                       osEE_rpc_request((CoreIdType)1U,
                                        RPC_SVC_ACTIVATE_TASK,
                                        (uint32_t)1U, 0U));
    }
    TEST_ASSERT_EQ(E_OS_CORE,
                   osEE_rpc_request((CoreIdType)1U, RPC_SVC_ACTIVATE_TASK,
                                    (uint32_t)1U, 0U));
    TEST_ASSERT_EQ((uint16_t)OS_RPC_QUEUE_DEPTH,
                   osEE_rpc_get_pending((CoreIdType)1U));
    TEST_ASSERT_EQ(E_OK,
                   osEE_rpc_request_async((CoreIdType)0U,
                                          RPC_SVC_ACTIVATE_TASK,
                                          (uint32_t)0U, 0U));
}

static void test_action_queue(void)
{
    StatusType status;
    uint8_t i;

    TEST_BEGIN("MC4: asynchronous action queue and async service APIs");
    test_prepare_fixture();

    TEST_ASSERT_EQ(E_OS_ID, ActivateTaskAsyn((TaskType)MC_TASK_COUNT));
    TEST_ASSERT_EQ(E_OK, ActivateTaskAsyn((TaskType)1U));
    TEST_ASSERT_EQ(1U, test_ccbs[1].action_async_queue.count);
    TEST_ASSERT_EQ(1, test_signal_core_cnt[1]);
    test_core_id = (OsEE_core_id)1U;
    osEE_action_queue_consume(&test_ccbs[1]);
    TEST_ASSERT_EQ(0U, test_ccbs[1].action_async_queue.count);
    TEST_ASSERT_EQ(1U, test_tcbs[1].current_num_of_act);
    TEST_ASSERT_EQ(OSEE_TASK_READY, test_tcbs[1].status);
    TEST_ASSERT(test_ccbs[1].rq != NULL);

    test_prepare_fixture();
    test_tcbs[1].status = OSEE_TASK_WAITING;
    test_tcbs[1].wait_mask = (EventMaskType)0x03U;
    TEST_ASSERT_EQ(E_OK, SetEventAsyn((TaskType)1U, (EventMaskType)0x02U));
    osEE_action_queue_consume(&test_ccbs[1]);
    TEST_ASSERT_EQ(0x02U, test_tcbs[1].event_mask);
    TEST_ASSERT_EQ(OSEE_TASK_READY_STACKED, test_tcbs[1].status);

    TEST_ASSERT_EQ(E_OK, TerminateTaskAsyn((TaskType)1U));
    osEE_action_queue_consume(&test_ccbs[1]);
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, test_tcbs[1].status);
    TEST_ASSERT_EQ(0U, test_tcbs[1].current_num_of_act);

    test_prepare_fixture();
    for (i = 0U; i < (uint8_t)OS_ACTION_QUEUE_DEPTH; ++i) {
        TEST_ASSERT_EQ(E_OK, osEE_action_queue_enqueue((CoreIdType)1U,
                                                       ACTION_ACTIVATE_TASK,
                                                       (uint32_t)1U, 0U));
    }
    TEST_ASSERT_EQ(E_OS_CORE,
                   osEE_action_queue_enqueue((CoreIdType)1U,
                                             ACTION_ACTIVATE_TASK,
                                             (uint32_t)1U, 0U));
    TEST_ASSERT_EQ(E_OS_ID,
                   osEE_action_queue_enqueue((CoreIdType)MC_CORE_COUNT,
                                             ACTION_ACTIVATE_TASK,
                                             (uint32_t)1U, 0U));
    TEST_ASSERT_EQ(E_OS_VALUE,
                   osEE_action_queue_enqueue((CoreIdType)1U,
                                             (OsEE_ActionType)3U,
                                             (uint32_t)1U, 0U));

    /* Combined safe-point consumer drains both RPC and action queues. */
    test_prepare_fixture();
    test_core_id = (OsEE_core_id)0U;
    TEST_ASSERT_EQ(E_OS_SYS_RPC_REQUEST_PENDING,
                   osEE_rpc_request((CoreIdType)1U, RPC_SVC_ACTIVATE_TASK,
                                    (uint32_t)1U, 0U));
    TEST_ASSERT_EQ(E_OK, osEE_action_queue_enqueue((CoreIdType)1U,
                                                   ACTION_SET_EVENT,
                                                   (uint32_t)1U,
                                                   (uint32_t)0x04U));
    test_core_id = (OsEE_core_id)1U;
    osEE_do_action_async();
    TEST_ASSERT_EQ(1U, test_tcbs[1].current_num_of_act);
    TEST_ASSERT_EQ(0x04U, test_tcbs[1].event_mask);
    TEST_ASSERT_EQ(0U, osEE_rpc_get_pending((CoreIdType)1U));
    TEST_ASSERT_EQ(0U, test_ccbs[1].action_async_queue.count);
    (void)status;
}

static void test_barriers_and_spinlocks(void)
{
    OsEE_barrier_t barrier;
    OsEE_spin_lock lock = 0U;

    TEST_BEGIN("MC5: reusable barriers, callbacks, recursive spinlocks");
    test_prepare_fixture();

    osEE_barrier_init(&barrier, (CoreNumType)MC_CORE_COUNT);
    TEST_ASSERT_EQ(0x07U, barrier.wait_mask);
    test_core_id = (OsEE_core_id)0U;
    barrier.enter_mask = (CoreMaskType)0x06U;
    osEE_sync_cores(&barrier);
    TEST_ASSERT_EQ(0U, barrier.enter_mask);
    TEST_ASSERT_EQ(0x06U, barrier.exit_mask);
    barrier.enter_mask = (CoreMaskType)0x06U;
    osEE_sync_cores(&barrier);
    TEST_ASSERT_EQ(0U, barrier.enter_mask);
    TEST_ASSERT_EQ(0x06U, barrier.exit_mask);

    /* Barrier 3 callback starts hardware counters exactly once. */
    TEST_ASSERT_EQ(0, test_hw_start_cnt);
    KDB.start_barrier_3.enter_mask = (CoreMaskType)0x06U;
    osEE_sync_cores(&KDB.start_barrier_3);
    TEST_ASSERT_EQ(1, test_hw_start_cnt);
    KDB.start_barrier_3.enter_mask = (CoreMaskType)0x06U;
    osEE_sync_cores(&KDB.start_barrier_3);
    TEST_ASSERT_EQ(1, test_hw_start_cnt);

    /* Owner-aware recursive spinlock behavior. */
    test_core_id = (OsEE_core_id)0U;
    osEE_hal_spin_init_lock(&lock);
    TEST_ASSERT_EQ(OSEE_CORE_ID_INVALID, osEE_hal_spin_get_owner(&lock));
    TEST_ASSERT(osEE_hal_spin_try_lock(&lock) == OSEE_TRUE);
    TEST_ASSERT_EQ(0U, osEE_hal_spin_get_owner(&lock));
    TEST_ASSERT(osEE_hal_spin_try_lock(&lock) == OSEE_TRUE);
    TEST_ASSERT_EQ(0U, osEE_hal_spin_get_owner(&lock));
    test_core_id = (OsEE_core_id)1U;
    TEST_ASSERT(osEE_hal_spin_try_lock(&lock) == OSEE_FALSE);
    TEST_ASSERT_EQ(0U, osEE_hal_spin_get_owner(&lock));
    osEE_hal_spin_unlock(&lock);
    TEST_ASSERT_EQ(0U, osEE_hal_spin_get_owner(&lock));
    test_core_id = (OsEE_core_id)0U;
    osEE_hal_spin_unlock(&lock);
    TEST_ASSERT_EQ(0U, osEE_hal_spin_get_owner(&lock));
    osEE_hal_spin_unlock(&lock);
    TEST_ASSERT_EQ(OSEE_CORE_ID_INVALID, osEE_hal_spin_get_owner(&lock));
    test_core_id = (OsEE_core_id)1U;
    TEST_ASSERT(osEE_hal_spin_try_lock(&lock) == OSEE_TRUE);
    TEST_ASSERT_EQ(1U, osEE_hal_spin_get_owner(&lock));
    osEE_hal_spin_unlock(&lock);
    TEST_ASSERT_EQ(OSEE_CORE_ID_INVALID, osEE_hal_spin_get_owner(&lock));
}

static void test_startos_master_smoke(void)
{
    TEST_BEGIN("MC6: StartOS master flow with multicore barriers configured");
    test_prepare_fixture();

    /* Simulate that only the master core participates in this smoke run. */
    KDB.start_barrier_1.wait_mask = (CoreMaskType)0x01U;
    KDB.start_barrier_2.wait_mask = (CoreMaskType)0x01U;
    KDB.start_barrier_3.wait_mask = (CoreMaskType)0x01U;
    KDB.shutdown_barrier.wait_mask = (CoreMaskType)0x01U;

    TEST_ASSERT_EQ(E_OK, StartOS((AppModeType)0U));
    TEST_ASSERT_EQ(OS_STATE_STARTED, KDB.osState);
    TEST_ASSERT_EQ(OS_STATE_STARTED, test_ccbs[0].coreState);
    TEST_ASSERT_EQ(OSEE_KERNEL_STARTED, test_ccbs[0].os_status);
    TEST_ASSERT_EQ(1, test_startup_hook_cnt);
    TEST_ASSERT_EQ(0, test_error_hook_cnt);
    TEST_ASSERT_EQ(1, test_hw_start_cnt);
    TEST_ASSERT_EQ(0x01U, KDB.ar_core_mask);
    TEST_ASSERT_EQ(0x01U, KCB.ar_core_mask);
    TEST_ASSERT_EQ(1U, KCB.ar_num_core_started);
    TEST_ASSERT_EQ((AppModeType)0U, GetActiveApplicationMode());
}

static void test_shutdown_all_cores(void)
{
    TEST_BEGIN("MC6: ShutdownOS barrier, shutdown mask and global flags");
    test_prepare_fixture();

    test_ccbs[0].coreState = OS_STATE_STARTED;
    test_ccbs[0].os_status = OSEE_KERNEL_STARTED;
    KDB.osState = OS_STATE_STARTED;
    KDB.ar_core_mask = (CoreMaskType)0x01U;
    KCB.ar_core_mask = (CoreMaskType)0x01U;
    KDB.ar_num_core_started = 1U;
    KCB.ar_num_core_started = 1U;

    ShutdownAllCores((StatusType)7U);
    TEST_ASSERT(KCB.global_shutdown_flag == TRUE);
    TEST_ASSERT_EQ((StatusType)7U, KCB.init_error);
    TEST_ASSERT_EQ((StatusType)7U, test_last_shutdown_error);
    TEST_ASSERT_EQ(1, test_shutdown_hook_cnt);
    TEST_ASSERT_EQ(1, test_cpu_shutdown_cnt);
    TEST_ASSERT_EQ(1, test_mc_shutdown_cnt);
    TEST_ASSERT_EQ(0x01U, KDB.ar_shutdown_mask);
    TEST_ASSERT_EQ(0x01U, KCB.ar_shutdown_mask);
    TEST_ASSERT_EQ(0U, KDB.ar_num_core_started);
    TEST_ASSERT_EQ(0U, KCB.ar_num_core_started);
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, KDB.osState);
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, test_ccbs[0].coreState);
    TEST_ASSERT_EQ(OSEE_KERNEL_SHUTDOWN, test_ccbs[0].os_status);
    TEST_ASSERT_EQ(OSEE_CORE_SHUTDOWN,
                   osEE_multicore_get_state(OS_CORE_ID_MASTER));

    /* Shutdown ISR entry uses the saved per-core error. */
    test_prepare_fixture();
    test_ccbs[0].coreState = OS_STATE_STARTED;
    test_ccbs[0].os_status = OSEE_KERNEL_STARTED;
    KDB.osState = OS_STATE_STARTED;
    osEE_hal_set_shutdown_error(OS_CORE_ID_MASTER, E_OS_STATE);
    osEE_shutdown_isr_handler();
    TEST_ASSERT_EQ(E_OS_STATE, test_last_shutdown_error);
    TEST_ASSERT_EQ(0x01U, KCB.ar_shutdown_mask);
    TEST_ASSERT_EQ(1, test_shutdown_hook_cnt);
}

int main(void)
{
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    test_types_and_initialization();
    test_start_core_api();
    test_rpc_request_and_handler();
    test_action_queue();
    test_barriers_and_spinlocks();
    test_startos_master_smoke();
    test_shutdown_all_cores();

    printf("\n%d tests, %d failure(s)\n", Test_Total, Test_Failed);
    return (Test_Failed == 0) ? 0 : 1;
}
