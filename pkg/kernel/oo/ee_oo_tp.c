/**
 * @file    ee_oo_tp.c
 * @brief   SmartCarOs timing protection implementation.
 */

#include "ee_oo_tp.h"

#if (defined(OSEE_HAS_TIMING_PROTECTION))

#include "ee_kernel.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK))
#include "ee_oo_protection.h"
#endif

OsEE_TpCtrlType osEE_tp_table[OSEE_TP_TASK_NUMBER];
OsEE_TpIsrType osEE_tp_isr_table[OSEE_TP_ISR_NUMBER];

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

static void osEE_tp_report(StatusType error, uint32_t param1, uint32_t param2)
{
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK))
    (void)osEE_ar_call_protection_error(error, param1, param2);
#else
    (void)error;
    (void)param1;
    (void)param2;
#endif
}

static TaskType osEE_tp_curr_task(void)
{
    OsEE_CDB *p_cdb = osEE_get_curr_core();

    if ((p_cdb == NULL) || (p_cdb->p_ccb == NULL) ||
        (p_cdb->p_ccb->p_curr == NULL)) {
        return INVALID_TASK;
    }
    return (TaskType)p_cdb->p_ccb->p_curr->tid;
}

void osEE_tp_init(void)
{
    TaskType task;
    uint8_t isr_id;

    for (task = 0U; task < (TaskType)OSEE_TP_TASK_NUMBER; ++task) {
        osEE_tp_table[task].execBudgetTicks = 0U;
        osEE_tp_table[task].arrivalBudgetTicks = 0U;
        osEE_tp_table[task].lockBudgetTicks = 0U;
        osEE_tp_table[task].execStartTime = 0U;
        osEE_tp_table[task].lastArrivalTime = 0U;
        osEE_tp_table[task].lockStartTime = 0U;
        osEE_tp_table[task].execUsedMax = 0U;
        osEE_tp_table[task].lockUsedMax = 0U;
        osEE_tp_table[task].arrivalMin = 0U;
        osEE_tp_table[task].execTimingActive = FALSE;
        osEE_tp_table[task].lockTimingActive = FALSE;
        osEE_tp_table[task].execAccum = 0U;
        osEE_tp_table[task].lockNesting = 0U;
        osEE_tp_table[task].execReported = FALSE;
        osEE_tp_table[task].lockReported = FALSE;
    }
    for (isr_id = 0U; isr_id < (uint8_t)OSEE_TP_ISR_NUMBER; ++isr_id) {
        osEE_tp_isr_table[isr_id].execBudgetTicks = 0U;
        osEE_tp_isr_table[isr_id].execStartTime = 0U;
        osEE_tp_isr_table[isr_id].execUsedMax = 0U;
        osEE_tp_isr_table[isr_id].active = FALSE;
        osEE_tp_isr_table[isr_id].reported = FALSE;
    }
}

StatusType osEE_tp_set_config(TaskType task, uint32_t execution_budget,
                              uint32_t arrival_interval, uint32_t lock_budget)
{
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return E_OS_ID;
    }
    osEE_tp_table[task].execBudgetTicks = execution_budget;
    osEE_tp_table[task].arrivalBudgetTicks = arrival_interval;
    osEE_tp_table[task].lockBudgetTicks = lock_budget;
    return E_OK;
}

StatusType osEE_tp_set_isr_config(uint8_t isr_id, uint32_t execution_budget)
{
    if (isr_id >= (uint8_t)OSEE_TP_ISR_NUMBER) {
        return E_OS_ID;
    }
    osEE_tp_isr_table[isr_id].execBudgetTicks = execution_budget;
    return E_OK;
}

void osEE_tp_task_start(TaskType task)
{
    OsEE_TpCtrlType *p_tp;
    uint32_t now;
    uint32_t arrival_delta;

    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return;
    }

    p_tp = &osEE_tp_table[task];
    now = osEE_tp_hal_get_tick();

    if ((p_tp->arrivalBudgetTicks != 0U) &&
        (p_tp->lastArrivalTime != 0U)) {
        arrival_delta = (uint32_t)(now - p_tp->lastArrivalTime);
        if ((p_tp->arrivalMin == 0U) || (arrival_delta < p_tp->arrivalMin)) {
            p_tp->arrivalMin = arrival_delta;
        }
        if (arrival_delta < p_tp->arrivalBudgetTicks) {
            osEE_tp_report(E_OS_TP_ARRIVAL, (uint32_t)task, arrival_delta);
            return;
        }
    } else if (p_tp->lastArrivalTime != 0U) {
        arrival_delta = (uint32_t)(now - p_tp->lastArrivalTime);
        if ((p_tp->arrivalMin == 0U) || (arrival_delta < p_tp->arrivalMin)) {
            p_tp->arrivalMin = arrival_delta;
        }
    }

    p_tp->lastArrivalTime = now;
    p_tp->execStartTime = now;
    p_tp->execTimingActive = TRUE;
    p_tp->execReported = FALSE;
}

void osEE_tp_task_stop(TaskType task)
{
    OsEE_TpCtrlType *p_tp;
    uint32_t now;
    uint32_t elapsed;

    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return;
    }

    p_tp = &osEE_tp_table[task];
    if (p_tp->execTimingActive == FALSE) {
        return;
    }

    now = osEE_tp_hal_get_tick();
    elapsed = (uint32_t)(now - p_tp->execStartTime);
    p_tp->execTimingActive = FALSE;
    p_tp->execAccum += elapsed;

    if (elapsed > p_tp->execUsedMax) {
        p_tp->execUsedMax = elapsed;
    }

    if ((p_tp->execBudgetTicks != 0U) &&
        (elapsed > p_tp->execBudgetTicks) &&
        (p_tp->execReported == FALSE)) {
        p_tp->execReported = TRUE;
        osEE_tp_report(E_OS_TP_EXECUTION, (uint32_t)task, elapsed);
    }
}

void osEE_tp_handle_interarrival_task(TaskType task)
{
    OsEE_TpCtrlType *p_tp;
    uint32_t now;
    uint32_t arrival_delta;

    if ((task >= (TaskType)OSEE_TP_TASK_NUMBER) ||
        (osEE_tp_table[task].execTimingActive != FALSE)) {
        return;
    }
    p_tp = &osEE_tp_table[task];
    if ((p_tp->arrivalBudgetTicks == 0U) ||
        (p_tp->lastArrivalTime == 0U)) {
        return;
    }
    now = osEE_tp_hal_get_tick();
    arrival_delta = (uint32_t)(now - p_tp->lastArrivalTime);
    if ((p_tp->arrivalMin == 0U) || (arrival_delta < p_tp->arrivalMin)) {
        p_tp->arrivalMin = arrival_delta;
    }
    if (arrival_delta < p_tp->arrivalBudgetTicks) {
        osEE_tp_report(E_OS_TP_ARRIVAL, (uint32_t)task, arrival_delta);
    }
}

void osEE_tp_handle_interarrival(void)
{
    TaskType task = osEE_tp_curr_task();

    if (task != INVALID_TASK) {
        osEE_tp_handle_interarrival_task(task);
    }
}

StatusType osEE_tp_lock(TaskType task)
{
    OsEE_TpCtrlType *p_tp;

    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return E_OS_ID;
    }
    p_tp = &osEE_tp_table[task];
    if (p_tp->lockTimingActive == FALSE) {
        p_tp->lockStartTime = osEE_tp_hal_get_tick();
        p_tp->lockTimingActive = TRUE;
        p_tp->lockReported = FALSE;
    }
    if (p_tp->lockNesting < 0xFFFFFFFFUL) {
        ++p_tp->lockNesting;
    }
    return E_OK;
}

StatusType osEE_tp_unlock(TaskType task)
{
    OsEE_TpCtrlType *p_tp;
    uint32_t now;
    uint32_t elapsed;

    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return E_OS_ID;
    }
    p_tp = &osEE_tp_table[task];
    if (p_tp->lockNesting > 0U) {
        --p_tp->lockNesting;
    }
    if ((p_tp->lockNesting == 0U) && (p_tp->lockTimingActive != FALSE)) {
        now = osEE_tp_hal_get_tick();
        elapsed = (uint32_t)(now - p_tp->lockStartTime);
        p_tp->lockTimingActive = FALSE;
        if (elapsed > p_tp->lockUsedMax) {
            p_tp->lockUsedMax = elapsed;
        }
        if ((p_tp->lockBudgetTicks != 0U) &&
            (elapsed > p_tp->lockBudgetTicks) &&
            (p_tp->lockReported == FALSE)) {
            p_tp->lockReported = TRUE;
            osEE_tp_report(E_OS_TP_LOCK, (uint32_t)task, elapsed);
        }
    }
    return E_OK;
}

void osEE_tp_lock_start(void)
{
    TaskType task = osEE_tp_curr_task();

    if (task != INVALID_TASK) {
        (void)osEE_tp_lock(task);
    }
}

void osEE_tp_lock_stop(void)
{
    TaskType task = osEE_tp_curr_task();

    if (task != INVALID_TASK) {
        (void)osEE_tp_unlock(task);
    }
}

void osEE_tp_isr_enter(uint8_t isr_id)
{
    OsEE_TpIsrType *p_isr;

    if (isr_id >= (uint8_t)OSEE_TP_ISR_NUMBER) {
        return;
    }
    p_isr = &osEE_tp_isr_table[isr_id];
    p_isr->execStartTime = osEE_tp_hal_get_tick();
    p_isr->active = TRUE;
    p_isr->reported = FALSE;
}

void osEE_tp_isr_exit(uint8_t isr_id)
{
    OsEE_TpIsrType *p_isr;
    uint32_t elapsed;

    if (isr_id >= (uint8_t)OSEE_TP_ISR_NUMBER) {
        return;
    }
    p_isr = &osEE_tp_isr_table[isr_id];
    if (p_isr->active == FALSE) {
        return;
    }
    elapsed = (uint32_t)(osEE_tp_hal_get_tick() - p_isr->execStartTime);
    p_isr->active = FALSE;
    if (elapsed > p_isr->execUsedMax) {
        p_isr->execUsedMax = elapsed;
    }
    if ((p_isr->execBudgetTicks != 0U) &&
        (elapsed > p_isr->execBudgetTicks) &&
        (p_isr->reported == FALSE)) {
        p_isr->reported = TRUE;
        osEE_tp_report(E_OS_TP_ISR_EXEC, (uint32_t)isr_id, elapsed);
    }
}

void osEE_tp_tick(void)
{
    TaskType task;
    uint8_t isr_id;
    uint32_t now = osEE_tp_hal_get_tick();

    for (task = 0U; task < (TaskType)OSEE_TP_TASK_NUMBER; ++task) {
        OsEE_TpCtrlType *p_tp = &osEE_tp_table[task];

        if (p_tp->execTimingActive != FALSE) {
            uint32_t elapsed = (uint32_t)(now - p_tp->execStartTime);
            if (elapsed > p_tp->execUsedMax) {
                p_tp->execUsedMax = elapsed;
            }
            if ((p_tp->execBudgetTicks != 0U) &&
                (elapsed > p_tp->execBudgetTicks) &&
                (p_tp->execReported == FALSE)) {
                p_tp->execReported = TRUE;
                osEE_tp_report(E_OS_TP_EXECUTION, (uint32_t)task, elapsed);
            }
        }

        if (p_tp->lockTimingActive != FALSE) {
            uint32_t elapsed = (uint32_t)(now - p_tp->lockStartTime);
            if (elapsed > p_tp->lockUsedMax) {
                p_tp->lockUsedMax = elapsed;
            }
            if ((p_tp->lockBudgetTicks != 0U) &&
                (elapsed > p_tp->lockBudgetTicks) &&
                (p_tp->lockReported == FALSE)) {
                p_tp->lockReported = TRUE;
                osEE_tp_report(E_OS_TP_LOCK, (uint32_t)task, elapsed);
            }
        }
    }

    for (isr_id = 0U; isr_id < (uint8_t)OSEE_TP_ISR_NUMBER; ++isr_id) {
        OsEE_TpIsrType *p_isr = &osEE_tp_isr_table[isr_id];
        if (p_isr->active != FALSE) {
            uint32_t elapsed = (uint32_t)(now - p_isr->execStartTime);
            if (elapsed > p_isr->execUsedMax) {
                p_isr->execUsedMax = elapsed;
            }
            if ((p_isr->execBudgetTicks != 0U) &&
                (elapsed > p_isr->execBudgetTicks) &&
                (p_isr->reported == FALSE)) {
                p_isr->reported = TRUE;
                osEE_tp_report(E_OS_TP_ISR_EXEC, (uint32_t)isr_id, elapsed);
            }
        }
    }
}

uint32_t osEE_tp_get_exec_time(TaskType task)
{
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return 0U;
    }
    return osEE_tp_table[task].execAccum;
}

uint32_t osEE_tp_get_task_max_exec(TaskType task)
{
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return 0U;
    }
    return osEE_tp_table[task].execUsedMax;
}

uint32_t osEE_tp_get_task_max_lock(TaskType task)
{
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return 0U;
    }
    return osEE_tp_table[task].lockUsedMax;
}

uint32_t osEE_tp_get_task_min_arrival(TaskType task)
{
    if (task >= (TaskType)OSEE_TP_TASK_NUMBER) {
        return 0U;
    }
    return osEE_tp_table[task].arrivalMin;
}

uint32_t osEE_tp_get_isr_max_exec(uint8_t isr_id)
{
    if (isr_id >= (uint8_t)OSEE_TP_ISR_NUMBER) {
        return 0U;
    }
    return osEE_tp_isr_table[isr_id].execUsedMax;
}

#endif /* OSEE_HAS_TIMING_PROTECTION */
