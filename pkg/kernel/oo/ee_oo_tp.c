/**
 * @file    ee_oo_tp.c
 * @brief   时序保护实现。
 */

#include "ee_oo_tp.h"

#if (defined(OSEE_HAS_TIMING_PROTECTION))

#include "ee_kernel.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
#include "ee_oo_protection.h"
#endif

typedef struct OsEE_TpTaskStateType_tag {
    uint32_t start_tick;
    uint32_t exec_accum;
    uint32_t last_arrival;
    uint32_t lock_start;
    uint8_t  active;
    uint8_t  locked;
} OsEE_TpTaskStateType;

static OsEE_TpTaskConfigType osEE_tp_config[OSEE_TP_TASK_NUMBER];
static OsEE_TpTaskStateType osEE_tp_state[OSEE_TP_TASK_NUMBER];

#if defined(__GNUC__)
#define OSEE_TP_WEAK    __attribute__((weak))
#else
#define OSEE_TP_WEAK
#endif

OSEE_TP_WEAK uint32_t osEE_tp_hal_get_tick(void)
{
    static uint32_t host_tick;
    ++host_tick;
    return host_tick;
}

/**
 * @brief  上报时序保护错误。
 */
static void osEE_tp_report(StatusType error)
{
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
    (void)osEE_ar_call_protection_error(error);
#else
    (void)error;
#endif
}

void osEE_tp_init(void)
{
    TaskType task;

    for (task = 0U; task < (TaskType)OSEE_TP_TASK_NUMBER; ++task) {
        osEE_tp_config[task].execution_budget = 0U;
        osEE_tp_config[task].arrival_interval = 0U;
        osEE_tp_config[task].lock_budget = 0U;
        osEE_tp_state[task].start_tick = 0U;
        osEE_tp_state[task].exec_accum = 0U;
        osEE_tp_state[task].last_arrival = 0U;
        osEE_tp_state[task].lock_start = 0U;
        osEE_tp_state[task].active = 0U;
        osEE_tp_state[task].locked = 0U;
    }
}

StatusType osEE_tp_set_config(TaskType task, uint32_t execution_budget,
                              uint32_t arrival_interval, uint32_t lock_budget)
{
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return E_OS_ID;
    }
    osEE_tp_config[task].execution_budget = execution_budget;
    osEE_tp_config[task].arrival_interval = arrival_interval;
    osEE_tp_config[task].lock_budget = lock_budget;
    return E_OK;
}

void osEE_tp_task_start(TaskType task)
{
    uint32_t now;

    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return;
    }

    now = osEE_tp_hal_get_tick();
    if ((osEE_tp_config[task].arrival_interval != 0U) &&
        (osEE_tp_state[task].last_arrival != 0U) &&
        ((uint32_t)(now - osEE_tp_state[task].last_arrival) <
         osEE_tp_config[task].arrival_interval)) {
        osEE_tp_report(E_OS_PROTECTION_ARRIVAL);
    }

    osEE_tp_state[task].last_arrival = now;
    osEE_tp_state[task].start_tick = now;
    osEE_tp_state[task].active = 1U;
}

void osEE_tp_task_stop(TaskType task)
{
    uint32_t now;
    uint32_t elapsed;

    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return;
    }

    now = osEE_tp_hal_get_tick();
    elapsed = (uint32_t)(now - osEE_tp_state[task].start_tick);
    osEE_tp_state[task].exec_accum += elapsed;
    osEE_tp_state[task].active = 0U;

    if ((osEE_tp_config[task].execution_budget != 0U) &&
        (elapsed > osEE_tp_config[task].execution_budget)) {
        osEE_tp_report(E_OS_PROTECTION_TIME);
    }
}

void osEE_tp_handle_interarrival_task(TaskType task)
{
    osEE_tp_task_start(task);
}

void osEE_tp_handle_interarrival(void)
{
    OsEE_CDB *p_cdb;
    OsEE_TDB *p_curr;
    TaskType task;
    uint32_t now;

    p_cdb = osEE_get_curr_core();
    if ((p_cdb == NULL) || (p_cdb->p_ccb == NULL)) {
        return;
    }
    p_curr = p_cdb->p_ccb->p_curr;
    if (p_curr == NULL) {
        return;
    }
    task = (TaskType)p_curr->tid;
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return;
    }
    /* Normal task execution has already been announced through
     * osEE_task_time_start().  Only evaluate arrivals for tasks that are
     * not currently marked active (for example a service called from a
     * freshly activated context). */
    if (osEE_tp_state[task].active != 0U) {
        return;
    }
    if ((osEE_tp_config[task].arrival_interval == 0U) ||
        (osEE_tp_state[task].last_arrival == 0U)) {
        return;
    }
    now = osEE_tp_hal_get_tick();
    if ((uint32_t)(now - osEE_tp_state[task].last_arrival) <
        osEE_tp_config[task].arrival_interval) {
        osEE_tp_report(E_OS_PROTECTION_ARRIVAL);
    }
}

StatusType osEE_tp_lock(TaskType task)
{
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return E_OS_ID;
    }
    if (osEE_tp_state[task].locked == 0U) {
        osEE_tp_state[task].lock_start = osEE_tp_hal_get_tick();
        osEE_tp_state[task].locked = 1U;
    }
    return E_OK;
}

StatusType osEE_tp_unlock(TaskType task)
{
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return E_OS_ID;
    }
    osEE_tp_state[task].locked = 0U;
    return E_OK;
}

void osEE_tp_tick(void)
{
    TaskType task;
    uint32_t now = osEE_tp_hal_get_tick();

    for (task = 0U; task < (TaskType)OSEE_TP_TASK_NUMBER; ++task) {
        if ((osEE_tp_state[task].active != 0U) &&
            (osEE_tp_config[task].execution_budget != 0U) &&
            ((uint32_t)(now - osEE_tp_state[task].start_tick) >
             osEE_tp_config[task].execution_budget)) {
            osEE_tp_report(E_OS_PROTECTION_TIME);
        }

        if ((osEE_tp_state[task].locked != 0U) &&
            (osEE_tp_config[task].lock_budget != 0U) &&
            ((uint32_t)(now - osEE_tp_state[task].lock_start) >
             osEE_tp_config[task].lock_budget)) {
            osEE_tp_report(E_OS_PROTECTION_LOCKED);
        }
    }
}

uint32_t osEE_tp_get_exec_time(TaskType task)
{
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return 0U;
    }
    return osEE_tp_state[task].exec_accum;
}

#endif /* OSEE_HAS_TIMING_PROTECTION */
