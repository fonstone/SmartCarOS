/**
 * @file    test_os_extensions.c
 * @brief   Host tests for timing protection, ARTI/ORTI, DFX, stack monitoring,
 *          unified protection hooks and BSW DFX integration.
 */

#include <string.h>

#include "test_framework.h"
#include "ee_internal.h"
#include "ee_oo_tp.h"
#include "ee_oo_trace.h"
#include "ee_oo_protection.h"
#include "ee_oo_spinlock.h"
#include "ee_std_stack_monitoring.h"
#include "ee_std_dfx.h"

extern OsEE_KDB KDB;
extern OsEE_CDB CDB;
extern OsEE_KCB KCB;
extern OsEE_CCB CCB;

#define EXT_TASK_COUNT      4U
#define EXT_TASK_IDLE       (EXT_TASK_COUNT - 1U)

static OsEE_TCB ext_tcbs[EXT_TASK_COUNT];
static OsEE_TDB ext_tdbs[EXT_TASK_COUNT];
static OsEE_TDB * const ext_tdb_ptrs[EXT_TASK_COUNT] = {
    &ext_tdbs[0], &ext_tdbs[1], &ext_tdbs[2], &ext_tdbs[3]
};
static OsEE_SDB ext_sdbs[EXT_TASK_COUNT];
static OsEE_SCB ext_scbs[EXT_TASK_COUNT];
static OsEE_SN ext_sns[8];
static OsEE_MCB ext_mcbs[2];
static OsEE_MDB ext_mdbs[2];
static OsEE_MDB * const ext_res_ptrs[2] = { &ext_mdbs[0], &ext_mdbs[1] };

static uint32_t ext_tick;
static uint32_t ext_cycle_count;
static uint32_t ext_instret_count;

static ProtectionHookReturnType ext_policy;
static uint32_t ext_protection_calls;
static StatusType ext_protection_error;
static uint32_t ext_protection_param1;
static uint32_t ext_protection_param2;
static uint32_t ext_weak_hook_calls;
static uint32_t ext_runtime_hook_calls;
static boolean ext_reenter_on_hook;
static OsEE_os_context ext_hook_context;

static uint32_t ext_app_hook_calls;
static StatusType ext_app_hook_error;
static uint32_t ext_user_hook_calls;
static StatusType ext_user_hook_error;

static uint32_t ext_dem_report_calls;
static StatusType ext_dem_report_error;
static uint32_t ext_dlt_report_calls;
static StatusType ext_dlt_report_error;

static uint32_t ext_dfx_output_calls;
static uint32_t ext_dfx_dlt_calls;
static uint32_t ext_dfx_nvm_calls;
static uint32_t ext_dfx_xcp_calls;

static uintptr_t *ext_fp_chain;
static uint32_t ext_dump_sp;
static uint32_t ext_dump_pc;
static uint32_t ext_dump_lr;
static uint32_t ext_dump_status;
static uint32_t ext_dump_cause;
static uint32_t ext_dump_trapval;
static uint32_t ext_dump_gpr3;

/*==============================================================================
 * Strong hooks used by tests (overriding OS weak defaults)
 *============================================================================*/

uint32_t osEE_tp_hal_get_tick(void)
{
    return ext_tick;
}

uint32_t osEE_trace_hal_get_tick(void)
{
    return ext_tick;
}

uint32_t osEE_dfx_hal_get_tick(void)
{
    return ext_tick;
}

uint32_t osEE_dfx_hal_get_cycle_count(void)
{
    return ext_cycle_count;
}

uint32_t osEE_dfx_hal_get_instret_count(void)
{
    return ext_instret_count;
}

uintptr_t *osEE_dfx_hal_get_frame_pointer(void)
{
    return ext_fp_chain;
}

void osEE_hal_dump_registers(Dfx_RegDumpType *p_dump)
{
    if (p_dump == NULL) {
        return;
    }
    (void)memset(p_dump, 0, sizeof(*p_dump));
    p_dump->sp = ext_dump_sp;
    p_dump->pc = ext_dump_pc;
    p_dump->lr = ext_dump_lr;
    p_dump->status = ext_dump_status;
    p_dump->cause = ext_dump_cause;
    p_dump->trapval = ext_dump_trapval;
    p_dump->gpr[3] = ext_dump_gpr3;
}

void osEE_dfx_hal_output(const char *tag, uint32_t value)
{
    (void)tag;
    (void)value;
    ++ext_dfx_output_calls;
}

void osEE_dfx_hal_dlt(uint16_t msgId, const char *tag, uint32_t value)
{
    (void)msgId;
    (void)tag;
    (void)value;
    ++ext_dfx_dlt_calls;
}

OsEE_bool osEE_dfx_hal_nvm_write(const Dfx_ErrorSnapshotType *p_snapshot)
{
    return (p_snapshot != NULL) ? (++ext_dfx_nvm_calls, OSEE_TRUE)
                                : OSEE_FALSE;
}

void osEE_dfx_hal_xcp_sync(const Dfx_ErrorSnapshotType *p_snapshot)
{
    (void)p_snapshot;
    ++ext_dfx_xcp_calls;
}

void osEE_protection_hal_dem_report(StatusType error)
{
    ++ext_dem_report_calls;
    ext_dem_report_error = error;
}

void osEE_protection_hal_dlt_report(StatusType error, uint32_t param1,
                                    uint32_t param2)
{
    ++ext_protection_calls;
    ext_protection_error = error;
    ext_protection_param1 = param1;
    ext_protection_param2 = param2;
    ++ext_dlt_report_calls;
    ext_dlt_report_error = error;
}

ProtectionHookReturnType ProtectionHook(StatusType error)
{
    (void)error;
    ++ext_weak_hook_calls;
    ext_hook_context = CCB.os_context;
    if (ext_reenter_on_hook == TRUE) {
        ext_reenter_on_hook = FALSE;
        (void)osEE_ar_call_protection_error(E_OS_PROTECTION_EXCEPTION,
                                            0x31U, 0x32U);
    }
    return ext_policy;
}

static ProtectionHookReturnType ext_runtime_protection_hook(StatusType error)
{
    (void)error;
    ++ext_runtime_hook_calls;
    ext_hook_context = CCB.os_context;
    return ext_policy;
}

static void ext_application_hook(ApplicationType app, StatusType error)
{
    (void)app;
    ++ext_app_hook_calls;
    ext_app_hook_error = error;
}

static void ext_user_hook(StatusType error)
{
    ++ext_user_hook_calls;
    ext_user_hook_error = error;
}

/*==============================================================================
 * Fixture / helpers
 *============================================================================*/

static uint32_t ext_crc32_update(uint32_t crc, uint8_t byte)
{
    uint8_t bit;

    crc ^= (uint32_t)byte;
    for (bit = 0U; bit < 8U; ++bit) {
        if ((crc & 0x01UL) != 0UL) {
            crc = (uint32_t)((crc >> 1U) ^ 0xEDB88320UL);
        } else {
            crc = (uint32_t)(crc >> 1U);
        }
    }
    return crc;
}

static uint32_t ext_crc32(const void *data, size_t length)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFUL;
    size_t i;

    for (i = 0U; i < length; ++i) {
        crc = ext_crc32_update(crc, bytes[i]);
    }
    return (uint32_t)(crc ^ 0xFFFFFFFFUL);
}

static void ext_reset_counters(void)
{
    ext_protection_calls = 0U;
    ext_protection_error = E_OK;
    ext_protection_param1 = 0U;
    ext_protection_param2 = 0U;
    ext_weak_hook_calls = 0U;
    ext_runtime_hook_calls = 0U;
    ext_reenter_on_hook = FALSE;
    ext_hook_context = OSEE_KERNEL_CTX;
    ext_app_hook_calls = 0U;
    ext_app_hook_error = E_OK;
    ext_user_hook_calls = 0U;
    ext_user_hook_error = E_OK;
    ext_dem_report_calls = 0U;
    ext_dem_report_error = E_OK;
    ext_dlt_report_calls = 0U;
    ext_dlt_report_error = E_OK;
    ext_dfx_output_calls = 0U;
    ext_dfx_dlt_calls = 0U;
    ext_dfx_nvm_calls = 0U;
    ext_dfx_xcp_calls = 0U;
}

static void ext_prepare(void)
{
    MemSize i;

    (void)memset(&KDB, 0, sizeof(KDB));
    (void)memset(&CDB, 0, sizeof(CDB));
    (void)memset(&KCB, 0, sizeof(KCB));
    (void)memset(&CCB, 0, sizeof(CCB));
    (void)memset(ext_tcbs, 0, sizeof(ext_tcbs));
    (void)memset(ext_tdbs, 0, sizeof(ext_tdbs));
    (void)memset(ext_sdbs, 0, sizeof(ext_sdbs));
    (void)memset(ext_scbs, 0, sizeof(ext_scbs));
    (void)memset(ext_sns, 0, sizeof(ext_sns));
    (void)memset(ext_mcbs, 0, sizeof(ext_mcbs));
    (void)memset(ext_mdbs, 0, sizeof(ext_mdbs));

    for (i = 0U; i < EXT_TASK_COUNT; ++i) {
        ext_tdbs[i].p_tcb = &ext_tcbs[i];
        ext_tdbs[i].tid = (TaskType)i;
        ext_tdbs[i].ready_prio = (TaskPrio)(i + 1U);
        ext_tdbs[i].dispatch_prio = (TaskPrio)(i + 1U);
        ext_tdbs[i].max_num_of_act = 2U;
        ext_tdbs[i].task_type = (i == EXT_TASK_IDLE)
                                    ? OSEE_TASK_TYPE_IDLE
                                    : OSEE_TASK_TYPE_EXTENDED;
        ext_tdbs[i].hdb.p_sdb = &ext_sdbs[i];
        ext_tdbs[i].hdb.p_scb = &ext_scbs[i];
    }
    ext_tdbs[EXT_TASK_IDLE].ready_prio = PRIO_IDLE;
    ext_tdbs[EXT_TASK_IDLE].dispatch_prio = PRIO_IDLE;
    ext_tdbs[EXT_TASK_IDLE].max_num_of_act = 1U;

    for (i = 0U; i < 2U; ++i) {
        ext_mdbs[i].p_mcb = &ext_mcbs[i];
        ext_mdbs[i].mtx_prio = 1U;
        ext_mcbs[i].locked = OSEE_FALSE;
    }

    CDB.p_ccb = &CCB;
    CDB.p_idle_task = &ext_tdbs[EXT_TASK_IDLE];
    KDB.p_kcb = &KCB;
    KDB.p_tdb_ptr_array = &ext_tdb_ptrs;
    KDB.tdb_array_size = EXT_TASK_COUNT;
    KDB.p_sn_array = &ext_sns;
    KDB.sn_array_size = 8U;
    KDB.p_res_ptr_array = &ext_res_ptrs;
    KDB.res_array_size = 2U;

    osEE_kernel_data_init();
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK))
    osEE_protection_init();
#endif
#if (defined(OSEE_HAS_TIMING_PROTECTION))
    osEE_tp_init();
#endif
#if (defined(OSEE_HAS_ARTI))
    osEE_trace_init();
#endif
#if (defined(OSEE_HAS_DFX))
    osEE_dfx_init();
#endif
#if (defined(OSEE_HAS_SPINLOCKS))
    osEE_spinlock_init();
#endif
    CCB.p_curr = &ext_tdbs[0];
    ext_tick = 100U;
    ext_cycle_count = 0x12345678UL;
    ext_instret_count = 0x55AAUL;
    ext_policy = OSEE_PROTECTION_IGNORE;
    ext_fp_chain = NULL;
    ext_dump_sp = 0x20001000UL;
    ext_dump_pc = 0x08001234UL;
    ext_dump_lr = 0x08002345UL;
    ext_dump_status = 0x61000000UL;
    ext_dump_cause = 0x00000003UL;
    ext_dump_trapval = 0x20002000UL;
    ext_dump_gpr3 = 0xDEADBEEFUL;
    ext_reset_counters();
}

/*==============================================================================
 * J1: Timing protection
 *============================================================================*/

static void test_tp_execution_and_peak(void)
{
    TEST_BEGIN("TP J1.1/J1.5: execution budget and peak statistics");
    ext_prepare();
    ext_policy = OSEE_PROTECTION_IGNORE;
    TEST_ASSERT_EQ(E_OK, osEE_tp_set_config(0U, 10U, 0U, 0U));

    ext_tick = 100U;
    osEE_tp_task_start(0U);
    ext_tick = 115U;
    osEE_tp_task_stop(0U);
    TEST_ASSERT_EQ(1U, ext_protection_calls);
    TEST_ASSERT_EQ(E_OS_PROTECTION_TIME, ext_protection_error);
    TEST_ASSERT_EQ(0U, ext_protection_param1);
    TEST_ASSERT_EQ(15U, ext_protection_param2);
    TEST_ASSERT_EQ(15U, osEE_tp_get_task_max_exec(0U));
    TEST_ASSERT_EQ(15U, osEE_tp_get_exec_time(0U));

    ext_reset_counters();
    ext_tick = 200U;
    osEE_tp_task_start(0U);
    ext_tick = 205U;
    osEE_tp_task_stop(0U);
    TEST_ASSERT_EQ(0U, ext_protection_calls);
    TEST_ASSERT_EQ(15U, osEE_tp_get_task_max_exec(0U));
    TEST_ASSERT_EQ(20U, osEE_tp_get_exec_time(0U));
}

static void test_tp_arrival_and_min_interval(void)
{
    TEST_BEGIN("TP J1.2/J1.5: arrival interval budget and minimum tracking");
    ext_prepare();
    ext_policy = OSEE_PROTECTION_IGNORE;
    TEST_ASSERT_EQ(E_OK, osEE_tp_set_config(1U, 100U, 10U, 0U));

    ext_tick = 50U;
    osEE_tp_task_start(1U);
    ext_tick = 55U;
    osEE_tp_task_stop(1U);

    ext_tick = 57U;
    osEE_tp_task_start(1U);
    TEST_ASSERT_EQ(1U, ext_protection_calls);
    TEST_ASSERT_EQ(E_OS_PROTECTION_ARRIVAL, ext_protection_error);
    TEST_ASSERT_EQ(1U, ext_protection_param1);
    TEST_ASSERT_EQ(7U, ext_protection_param2);
    TEST_ASSERT_EQ(7U, osEE_tp_get_task_min_arrival(1U));

    ext_reset_counters();
    ext_tick = 80U;
    osEE_tp_task_start(1U);
    ext_tick = 80U;
    osEE_tp_task_stop(1U);
    TEST_ASSERT_EQ(0U, ext_protection_calls);
    TEST_ASSERT_EQ(7U, osEE_tp_get_task_min_arrival(1U));
}

static void test_tp_lock_budget_and_nesting(void)
{
    TEST_BEGIN("TP J1.3/J1.5: lock budget, nesting and peak");
    ext_prepare();
    ext_policy = OSEE_PROTECTION_IGNORE;
    TEST_ASSERT_EQ(E_OK, osEE_tp_set_config(0U, 100U, 0U, 5U));

    ext_tick = 100U;
    osEE_tp_lock_start();
    ext_tick = 103U;
    osEE_tp_lock_start();
    ext_tick = 104U;
    osEE_tp_lock_stop();
    TEST_ASSERT_EQ(0U, ext_protection_calls);
    ext_tick = 118U;
    osEE_tp_tick();
    TEST_ASSERT_EQ(1U, ext_protection_calls);
    TEST_ASSERT_EQ(E_OS_PROTECTION_LOCKED, ext_protection_error);
    TEST_ASSERT_EQ(0U, ext_protection_param1);
    TEST_ASSERT_EQ(18U, ext_protection_param2);
    TEST_ASSERT_EQ(18U, osEE_tp_get_task_max_lock(0U));
    ext_tick = 120U;
    osEE_tp_lock_stop();
    TEST_ASSERT_EQ(20U, osEE_tp_get_task_max_lock(0U));
    TEST_ASSERT_EQ(1U, ext_protection_calls);
}

static void test_tp_isr_budget(void)
{
    TEST_BEGIN("TP J1.4: ISR execution budget and peak");
    ext_prepare();
    ext_policy = OSEE_PROTECTION_IGNORE;
    TEST_ASSERT_EQ(E_OK, osEE_tp_set_isr_config(2U, 7U));

    ext_tick = 20U;
    osEE_tp_isr_enter(2U);
    ext_tick = 30U;
    osEE_tp_isr_exit(2U);
    TEST_ASSERT_EQ(1U, ext_protection_calls);
    TEST_ASSERT_EQ(E_OS_PROTECTION_TIME, ext_protection_error);
    TEST_ASSERT_EQ(2U, ext_protection_param1);
    TEST_ASSERT_EQ(10U, ext_protection_param2);
    TEST_ASSERT_EQ(10U, osEE_tp_get_isr_max_exec(2U));
    TEST_ASSERT_EQ(E_OS_ID, osEE_tp_set_isr_config(99U, 1U));
}

/*==============================================================================
 * J2: ARTI / ORTI
 *============================================================================*/

static void test_arti_ring_and_overflow(void)
{
    Arti_EventEntryType event;
    uint16_t i;

    TEST_BEGIN("ARTI J2.1/J2.2: event order, timestamp, 256-entry ring overflow");
    ext_prepare();
    TEST_ASSERT_EQ(0U, osEE_arti_get_event_count());
    TEST_ASSERT(osEE_arti_is_overflow() == FALSE);
    TEST_ASSERT(osEE_arti_read_event(&event) == FALSE);

    ext_tick = 1U;
    osEE_arti_record_event(ARTI_EVENT_TASK_ACTIVATE, 1U, 2U, 3U);
    ext_tick = 2U;
    osEE_arti_record_event(ARTI_EVENT_ISR_ENTER, 4U, 5U, 6U);
    ext_tick = 3U;
    osEE_arti_record_event(ARTI_EVENT_RESOURCE_GET, 7U, 8U, 9U);
    TEST_ASSERT_EQ(3U, osEE_arti_get_event_count());
    TEST_ASSERT(osEE_arti_is_overflow() == FALSE);
    TEST_ASSERT(osEE_arti_read_event(&event) == TRUE);
    TEST_ASSERT_EQ(1U, event.timestamp);
    TEST_ASSERT_EQ(ARTI_EVENT_TASK_ACTIVATE, event.eventId);
    TEST_ASSERT_EQ(1U, event.ctxId);
    TEST_ASSERT_EQ(2U, event.param1);
    TEST_ASSERT_EQ(3U, event.param2);
    TEST_ASSERT(osEE_arti_read_event(&event) == TRUE);
    TEST_ASSERT_EQ(ARTI_EVENT_ISR_ENTER, event.eventId);
    TEST_ASSERT_EQ(2U, event.timestamp);
    TEST_ASSERT_EQ(1U, osEE_arti_get_event_count());

    osEE_trace_reset();
    for (i = 0U; i < ARTI_MAX_EVENT_NUM; ++i) {
        ext_tick = (uint32_t)i;
        osEE_arti_record_event(ARTI_EVENT_TASK_READY, i, (uint16_t)(i + 1U),
                               (uint16_t)(i + 2U));
    }
    TEST_ASSERT_EQ(ARTI_MAX_EVENT_NUM, osEE_arti_get_event_count());
    TEST_ASSERT(osEE_arti_is_overflow() == FALSE);
    ext_tick = 500U;
    osEE_arti_record_event(ARTI_EVENT_TASK_READY, 0x1234U, 0xAAU, 0xBBU);
    TEST_ASSERT_EQ(ARTI_MAX_EVENT_NUM, osEE_arti_get_event_count());
    TEST_ASSERT(osEE_arti_is_overflow() == TRUE);
    TEST_ASSERT(osEE_arti_read_event(&event) == TRUE);
    TEST_ASSERT_EQ(1U, event.ctxId);
    TEST_ASSERT_EQ(1U, event.timestamp);
    for (i = 1U; i < ARTI_MAX_EVENT_NUM; ++i) {
        TEST_ASSERT(osEE_arti_read_event(&event) == TRUE);
    }
    TEST_ASSERT_EQ(0x1234U, event.ctxId);
    TEST_ASSERT_EQ(500U, event.timestamp);
    TEST_ASSERT_EQ(0U, osEE_arti_get_event_count());
}

static void test_arti_legacy_and_orti(void)
{
    OsEE_TraceEventRecordType legacy;
    TaskStateType state = OSEE_TASK_SUSPENDED;
    TaskType current = INVALID_TASK;
    boolean locked = FALSE;

    TEST_BEGIN("ARTI/ORTI J2.2/J2.3: legacy trace and ORTI queries");
    ext_prepare();
    ext_tcbs[0].status = OSEE_TASK_READY;
    ext_tcbs[1].status = OSEE_TASK_WAITING;
    ext_mcbs[0].locked = TRUE;
    ext_tick = 42U;
    osEE_trace_record(OSEE_TRACE_TASK_START, 0U, 77U);
    TEST_ASSERT_EQ(1U, osEE_trace_count());
    TEST_ASSERT(osEE_trace_read(0U, &legacy) == OSEE_TRUE);
    TEST_ASSERT_EQ(OSEE_TRACE_TASK_START, legacy.type);
    TEST_ASSERT_EQ(42U, legacy.timestamp);

    TEST_ASSERT_EQ(E_OK, ORTI_GetTaskStatus(0U, &state));
    TEST_ASSERT_EQ(READY, state);
    TEST_ASSERT_EQ(E_OK, ORTI_GetTaskStatus(1U, &state));
    TEST_ASSERT_EQ(WAITING, state);
    TEST_ASSERT_EQ(E_OS_ID, ORTI_GetTaskStatus(99U, &state));
    TEST_ASSERT_EQ(E_OS_PARAM_POINTER, ORTI_GetTaskStatus(0U, NULL));
    TEST_ASSERT_EQ(E_OK, ORTI_GetResourceStatus(0U, &locked));
    TEST_ASSERT(locked == TRUE);
    TEST_ASSERT_EQ(E_OS_ID, ORTI_GetResourceStatus(99U, &locked));
    TEST_ASSERT_EQ(E_OS_PARAM_POINTER, ORTI_GetResourceStatus(0U, NULL));
    TEST_ASSERT_EQ(E_OK, ORTI_GetCurrentTask(&current));
    TEST_ASSERT_EQ(0U, current);
}

/*==============================================================================
 * J3: DFX
 *============================================================================*/

static void test_dfx_stack_trace_and_snapshot(void)
{
    Dfx_ErrorSnapshotType snapshot;
    Dfx_ErrorSnapshotType cleared;
    uintptr_t frames[6];
    uint32_t checksum;

    TEST_BEGIN("DFX J3.1-J3.3: register dump, stack trace, snapshot CRC");
    ext_prepare();
    TEST_ASSERT(Dfx_GetErrorSnapshot(&snapshot) == FALSE);

    frames[0] = (uintptr_t)&frames[2];
    frames[1] = 0x11110001UL;
    frames[2] = (uintptr_t)&frames[4];
    frames[3] = 0x22220002UL;
    frames[4] = 0UL;
    frames[5] = 0UL;
    ext_fp_chain = frames;
    ext_tick = 0x1234U;
    CCB.p_curr = &ext_tdbs[1];

    Dfx_SaveErrorSnapshot((uint32_t)E_OS_PROTECTION_TIME, 0xABCU);
    TEST_ASSERT_EQ(1U, ext_dfx_dlt_calls);
    TEST_ASSERT_EQ(1U, ext_dfx_nvm_calls);
    TEST_ASSERT_EQ(1U, ext_dfx_xcp_calls);
    TEST_ASSERT(ext_dfx_output_calls >= 1U);

    (void)memset(&snapshot, 0, sizeof(snapshot));
    TEST_ASSERT(Dfx_GetErrorSnapshot(&snapshot) == TRUE);
    TEST_ASSERT_EQ(DFX_SNAPSHOT_MAGIC, snapshot.magic);
    TEST_ASSERT_EQ(E_OS_PROTECTION_TIME, snapshot.errorCode);
    TEST_ASSERT_EQ(0xABCU, snapshot.errorParam);
    TEST_ASSERT_EQ(1U, snapshot.taskId);
    TEST_ASSERT_EQ(0x1234U, snapshot.timestamp);
    TEST_ASSERT_EQ(2U, snapshot.stackDepth);
    TEST_ASSERT_EQ(0x11110001UL, snapshot.stackTrace[0]);
    TEST_ASSERT_EQ(0x22220002UL, snapshot.stackTrace[1]);
    TEST_ASSERT_EQ(ext_dump_sp, snapshot.regs.sp);
    TEST_ASSERT_EQ(ext_dump_pc, snapshot.regs.pc);
    TEST_ASSERT_EQ(ext_dump_lr, snapshot.regs.lr);
    TEST_ASSERT_EQ(ext_dump_status, snapshot.regs.status);
    TEST_ASSERT_EQ(ext_dump_cause, snapshot.regs.cause);
    TEST_ASSERT_EQ(ext_dump_trapval, snapshot.regs.trapval);
    TEST_ASSERT_EQ(ext_dump_gpr3, snapshot.regs.gpr[3]);

    checksum = ext_crc32(&snapshot,
                         sizeof(snapshot) - (uint32_t)sizeof(uint32_t));
    TEST_ASSERT_EQ(checksum, snapshot.checksum);
    TEST_ASSERT_EQ(ext_cycle_count, Dfx_GetCycleCount());
    TEST_ASSERT_EQ(ext_instret_count, Dfx_GetInstretCount());
    TEST_ASSERT(Dfx_GetErrorSnapshot(NULL) == FALSE);
    (void)memset(&cleared, 0, sizeof(cleared));
    TEST_ASSERT_EQ(0U, Dfx_StackTrace(NULL, 8U));
    TEST_ASSERT_EQ(1U, Dfx_StackTrace(snapshot.stackTrace, 1U));
}

static void test_dfx_compat_and_capture(void)
{
    OsEE_DfxRegistersType old_regs;
    OsEE_stack source[4] = { 1U, 2U, 3U, 4U };
    OsEE_stack target[4] = { 0U, 0U, 0U, 0U };

    TEST_BEGIN("DFX compat: legacy register dump and stack capture");
    ext_prepare();
    old_regs.pc = 1U;
    old_regs.sp = 2U;
    old_regs.lr = 3U;
    old_regs.psr = 4U;
    old_regs.cause = 5U;
    osEE_dfx_dump_registers(&old_regs);
    TEST_ASSERT_EQ(5U, ext_dfx_output_calls);
    TEST_ASSERT_EQ(4U, osEE_dfx_capture_stack(source, 4U, target));
    TEST_ASSERT_MEM(source, target, sizeof(target));
}

/*==============================================================================
 * Stack monitoring enhancement
 *============================================================================*/

static void test_stack_monitoring_all_contexts(void)
{
    OsEE_stack stack[64];
    OsEE_stack *p_tos = stack;
    OsEE_stack *p_bos = &stack[63];
    MemSize size;

    TEST_BEGIN("Stack J1/J4: sentinel, bounds, percent, ISR context and peaks");
    ext_prepare();
    ext_policy = OSEE_PROTECTION_IGNORE;
    size = (MemSize)((uint8_t *)p_bos - (uint8_t *)p_tos);
    osEE_stack_init(p_tos, p_bos);
    TEST_ASSERT_EQ(0U, osEE_stack_get_usage(p_tos, p_bos, p_bos));
    stack[62] = 0x11111111UL;
    stack[61] = 0x22222222UL;
    stack[60] = 0x33333333UL;
    TEST_ASSERT_EQ(12U, osEE_stack_get_usage(p_tos, p_bos, &stack[60]));
    {
        uint8_t percent = osEE_stack_calc_usage((const uint8_t *)p_tos,
                                                (uint32_t)size);
        TEST_ASSERT_EQ(4U, percent);
    }

    TEST_ASSERT(osEE_stack_check_overflow(p_tos, p_bos, p_tos) == FALSE);
    TEST_ASSERT(osEE_stack_check_overflow(p_tos, p_bos, &stack[64]) ==
                OSEE_TRUE);
    TEST_ASSERT(osEE_stack_check_overflow(p_tos, p_bos, (OsEE_stack *)0) ==
                OSEE_TRUE);
    stack[0] = 0x55555555UL;
    TEST_ASSERT(osEE_stack_check_overflow(p_tos, p_bos, p_tos) == OSEE_TRUE);

    osEE_stack_init_context(OSEE_STACK_CONTEXT_ISR, p_tos, p_bos);
    stack[50] = 0x77777777UL;
    TEST_ASSERT(osEE_stack_check_context(OSEE_STACK_CONTEXT_ISR,
                                         &stack[50]) == FALSE);
    TEST_ASSERT_EQ(20U, osEE_stack_get_context_peak_percent(
                            OSEE_STACK_CONTEXT_ISR));
    stack[0] = 0x66666666UL;
    TEST_ASSERT(osEE_stack_check_context(OSEE_STACK_CONTEXT_ISR,
                                         &stack[50]) == TRUE);
    TEST_ASSERT_EQ(1U, ext_protection_calls);
    TEST_ASSERT_EQ(E_OS_STACKFAULT, ext_protection_error);

    ext_reset_counters();
    osEE_stack_init_context(OSEE_STACK_CONTEXT_SYSTEM, p_tos, p_bos);
    TEST_ASSERT(osEE_stack_check_context(OSEE_STACK_CONTEXT_SYSTEM,
                                         p_bos) == FALSE);
}

static void test_stack_task_peak_queries(void)
{
    OsEE_stack stack[80];

    TEST_BEGIN("Stack J1: task peak percent/bytes queries");
    ext_prepare();
    ext_sdbs[0].p_bos = (OsEE_CTX *)&stack[79];
    ext_sdbs[0].stack_size = (size_t)((uint8_t *)&stack[79] -
                                      (uint8_t *)stack);
    ext_scbs[0].stack_usage = 40U;
    ext_scbs[0].p_tos = (OsEE_CTX *)&stack[69];
    TEST_ASSERT_EQ(40U, osEE_stack_get_peak(&ext_scbs[0]));
    TEST_ASSERT_EQ(12U, osEE_stack_get_peak_percent(0U));
    TEST_ASSERT_EQ(12U, osEE_stack_get_task_peak_percent(0U));
    TEST_ASSERT_EQ(0U, osEE_stack_get_peak_percent(99U));
}

/*==============================================================================
 * J4: unified protection hooks
 *============================================================================*/

static void test_protection_policies(void)
{
    ApplicationType app;
    StatusType allow_ret;

    TEST_BEGIN("Hooks J4.1/J4.3: policy exercise adapters and app hooks");
    ext_prepare();
    app = osEE_get_current_application_id();
    TEST_ASSERT(app < (ApplicationType)8U);

    /* IGNORE */
    ext_policy = OSEE_PROTECTION_IGNORE;
    TEST_ASSERT_EQ(E_OK, osEE_ar_call_protection_error(E_OS_PROTECTION_TIME,
                                                       0x1U, 0x2U));
    TEST_ASSERT_EQ(1U, ext_weak_hook_calls);
    TEST_ASSERT_EQ(1U, ext_protection_calls);

    /* TERMINATE_TASK */
    CCB.p_curr = &ext_tdbs[0];
    ext_tcbs[0].status = OSEE_TASK_RUNNING;
    ext_tcbs[0].current_num_of_act = 1U;
    ext_policy = OSEE_PROTECTION_TERMINATE_TASK;
    TEST_ASSERT_EQ(E_OK, osEE_ar_call_protection_error(E_OS_PROTECTION_TIME,
                                                       0x10U, 0x20U));
    TEST_ASSERT_EQ(OSEE_TASK_SUSPENDED, ext_tcbs[0].status);
    TEST_ASSERT_EQ(0U, ext_tcbs[0].current_num_of_act);

    /* TERMINATE_APPLICATION */
    ext_policy = OSEE_PROTECTION_TERMINATE_APPLICATION;
    TEST_ASSERT_EQ(E_OK, osEE_ar_call_protection_error(E_OS_PROTECTION_MEMORY,
                                                       0x30U, 0x40U));
    TEST_ASSERT_EQ(OSEE_APP_TERMINATED, osEE_get_application_state(app));

    /* RESTART_APPLICATION -> AllowAccess */
    ext_policy = OSEE_PROTECTION_RESTART_APPLICATION;
    TEST_ASSERT_EQ(E_OK, osEE_ar_call_protection_error(E_OS_PROTECTION_MEMORY,
                                                       0x50U, 0x60U));
    TEST_ASSERT_EQ(OSEE_APP_RESTARTING, osEE_get_application_state(app));
    allow_ret = osEE_allow_access(app);
    TEST_ASSERT_EQ(E_OK, allow_ret);
    TEST_ASSERT_EQ(OSEE_APP_ACCESSIBLE, osEE_get_application_state(app));

    /* SHUTDOWN */
    ext_policy = OSEE_PROTECTION_SHUTDOWN;
    TEST_ASSERT_EQ(E_OK, osEE_ar_call_protection_error(E_OS_PROTECTION_EXCEPTION,
                                                       0x70U, 0x80U));
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, KDB.osState);
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, CCB.coreState);
    TEST_ASSERT_EQ(E_OS_PROTECTION_EXCEPTION, CCB.last_error);
}

static void test_protection_reentry_shutdown(void)
{
    TEST_BEGIN("Hooks J4.2: reentrant protection error forces shutdown");
    ext_prepare();
    ext_policy = OSEE_PROTECTION_IGNORE;
    ext_reenter_on_hook = TRUE;
    TEST_ASSERT_EQ(E_OK, osEE_ar_call_protection_error(E_OS_PROTECTION_TIME,
                                                       1U, 2U));
    TEST_ASSERT_EQ(1U, ext_weak_hook_calls);
    TEST_ASSERT_EQ(OS_STATE_SHUTDOWN, KDB.osState);
    TEST_ASSERT_EQ(E_OS_SYS_INTERNAL_DEADLOCK, CCB.last_error);
}

static void test_hook_registration_and_reporting(void)
{
    uint32_t trace_count;
    Arti_EventEntryType trace[2];

    TEST_BEGIN("Hooks J4.1/J4.4: hook registration, context, ARTI/DFX/Dem/Dlt");
    ext_prepare();
    ext_policy = OSEE_PROTECTION_IGNORE;
    TEST_ASSERT_EQ(E_OK, osEE_register_protection_hook(ext_runtime_protection_hook));
    TEST_ASSERT_EQ(E_OK, osEE_register_application_hook(0U, ext_application_hook));
    TEST_ASSERT_EQ(E_OK, osEE_register_user_hook(ext_user_hook));
    TEST_ASSERT_EQ(E_OK, osEE_ar_call_protection_error(E_OS_PROTECTION_TIME,
                                                       0x11U, 0x22U));
    TEST_ASSERT_EQ(0U, ext_weak_hook_calls);
    TEST_ASSERT_EQ(1U, ext_runtime_hook_calls);
    TEST_ASSERT_EQ(1U, ext_protection_calls);
    TEST_ASSERT_EQ(OSEE_PROTECTIONHOOK_CTX, ext_hook_context);
    TEST_ASSERT_EQ(1U, ext_app_hook_calls);
    TEST_ASSERT_EQ(E_OS_PROTECTION_TIME, ext_app_hook_error);
    TEST_ASSERT_EQ(1U, ext_user_hook_calls);
    TEST_ASSERT_EQ(E_OS_PROTECTION_TIME, ext_user_hook_error);
    TEST_ASSERT_EQ(1U, ext_dem_report_calls);
    TEST_ASSERT_EQ(1U, ext_dlt_report_calls);
    TEST_ASSERT_EQ(1U, ext_dfx_dlt_calls);
    TEST_ASSERT_EQ(1U, ext_dfx_nvm_calls);
    trace_count = osEE_arti_get_event_count();
    TEST_ASSERT(trace_count >= 1U);
    TEST_ASSERT(osEE_arti_read_event(&trace[0]) == TRUE);
    TEST_ASSERT_EQ(ARTI_EVENT_PROTECTION_ERROR, trace[0].eventId);
    TEST_ASSERT_EQ(E_OS_PROTECTION_TIME, trace[0].ctxId);
    TEST_ASSERT_EQ(0x11U, trace[0].param1);
    TEST_ASSERT_EQ(0x22U, trace[0].param2);

    /* API error path reaches ErrorHook context and registered user hook. */
    ext_reset_counters();
    TEST_ASSERT_EQ(E_OS_ID, ActivateTask(INVALID_TASK));
    TEST_ASSERT_EQ(E_OS_ID, CCB.last_error);
    TEST_ASSERT_EQ(1U, ext_user_hook_calls);
    TEST_ASSERT_EQ(E_OS_ID, ext_user_hook_error);

    /* Unregister restores the weak ProtectionHook path. */
    TEST_ASSERT_EQ(E_OK, osEE_register_protection_hook(NULL));
    ext_reset_counters();
    TEST_ASSERT_EQ(E_OK, osEE_ar_call_protection_error(E_OS_PROTECTION_MEMORY,
                                                       0U, 0U));
    TEST_ASSERT_EQ(1U, ext_weak_hook_calls);
}

/*==============================================================================
 * Suite entry
 *============================================================================*/

void run_os_extension_tests(void)
{
    test_tp_execution_and_peak();
    test_tp_arrival_and_min_interval();
    test_tp_lock_budget_and_nesting();
    test_tp_isr_budget();
    test_arti_ring_and_overflow();
    test_arti_legacy_and_orti();
    test_dfx_stack_trace_and_snapshot();
    test_dfx_compat_and_capture();
    test_stack_monitoring_all_contexts();
    test_stack_task_peak_queries();
    test_protection_policies();
    test_protection_reentry_shutdown();
    test_hook_registration_and_reporting();
}
