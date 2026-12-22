/**
 * @file    ee_oo_spinlock.c
 * @brief   自旋锁实现：BMC CAS + 每任务锁栈 + LIFO 校验。
 */

#include "ee_oo_spinlock.h"

#if (defined(OSEE_HAS_SPINLOCKS))

#include "Bmc.h"
#include "ee_kernel.h"

#if (defined(OSEE_HAS_ARTI))
#include "ee_oo_trace.h"
#endif /* OSEE_HAS_ARTI */

#ifndef OSEE_TASK_NUMBER
#define OSEE_TASK_NUMBER   32U
#endif

#define OSEE_SPINLOCK_STACK_DEPTH   8U

typedef struct OsEE_SpinlockTaskState_tag {
    SpinlockIdType stack[OSEE_SPINLOCK_STACK_DEPTH];
    uint32_t depth;
} OsEE_SpinlockTaskState;

static OsEE_SpinlockType osEE_spinlocks[OSEE_SPINLOCK_NUMBER];
static OsEE_SpinlockTaskState osEE_spinlock_tasks[OSEE_TASK_NUMBER];

void osEE_spinlock_init(void)
{
    uint32_t i;

    for (i = 0U; i < OSEE_SPINLOCK_NUMBER; ++i) {
        osEE_spinlocks[i].lock = 0U;
        osEE_spinlocks[i].owner = 0xFFFFFFFFUL;
        osEE_spinlocks[i].nesting = 0U;
    }
    for (i = 0U; i < OSEE_TASK_NUMBER; ++i) {
        uint32_t j;
        for (j = 0U; j < OSEE_SPINLOCK_STACK_DEPTH; ++j) {
            osEE_spinlock_tasks[i].stack[j] = INVALID_SPINLOCK;
        }
        osEE_spinlock_tasks[i].depth = 0U;
    }
}

StatusType osEE_try_get_spinlock(SpinlockIdType id, TaskType task)
{
    OsEE_SpinlockType *spinlock;
    uint32_t expected;

    if (id >= (SpinlockIdType)OSEE_SPINLOCK_NUMBER) {
        return E_OS_ID;
    }
    if (task >= (TaskType)OSEE_TASK_NUMBER) {
        return E_OS_ID;
    }

    spinlock = &osEE_spinlocks[id];

    /* 同任务重入：仅累加计数。 */
    if ((spinlock->lock != 0U) && (spinlock->owner == (uint32_t)task)) {
        if (spinlock->nesting < 0xFFFFFFFFUL) {
            ++spinlock->nesting;
        }
        return E_OK;
    }

    expected = 0U;
    if (Bmc_CompareExchange_32(&spinlock->lock, expected, 1U) == BMC_FALSE) {
        return E_OS_SPINLOCK;
    }

    spinlock->owner = (uint32_t)task;
    spinlock->nesting = 1U;

    if (osEE_spinlock_tasks[task].depth == 0U) {
#if (defined(OSEE_HAS_TIMING_PROTECTION))
        (void)osEE_tp_lock(task);
#endif /* OSEE_HAS_TIMING_PROTECTION */
    }
    if (osEE_spinlock_tasks[task].depth < OSEE_SPINLOCK_STACK_DEPTH) {
        osEE_spinlock_tasks[task].stack[osEE_spinlock_tasks[task].depth] = id;
    }
    ++osEE_spinlock_tasks[task].depth;
#if (defined(OSEE_HAS_ARTI))
    osEE_arti_record_event(ARTI_EVENT_RESOURCE_GET, (uint16_t)id,
                           (uint16_t)task, 0U);
#endif /* OSEE_HAS_ARTI */

    return E_OK;
}

StatusType osEE_get_spinlock(SpinlockIdType id, TaskType task)
{
    StatusType ret;

    if (id >= (SpinlockIdType)OSEE_SPINLOCK_NUMBER) {
        return E_OS_ID;
    }

    /* 自旋等待，直到成功或发现重入死锁。 */
    for (;;) {
        ret = osEE_try_get_spinlock(id, task);
        if (ret == E_OK) {
            Bmc_ThreadFence();
            return E_OK;
        }
        if (ret == E_OS_ID) {
            return ret;
        }
    }
}

StatusType osEE_release_spinlock(SpinlockIdType id, TaskType task)
{
    OsEE_SpinlockType *spinlock;
    SpinlockIdType last;

    if ((id >= (SpinlockIdType)OSEE_SPINLOCK_NUMBER) ||
        (task >= (TaskType)OSEE_TASK_NUMBER)) {
        return E_OS_ID;
    }

    spinlock = &osEE_spinlocks[id];
    if ((spinlock->lock == 0U) || (spinlock->owner != (uint32_t)task)) {
        return E_OS_SPINLOCK;
    }

    /* LIFO 校验：必须释放最后获取的锁。 */
    if ((osEE_spinlock_tasks[task].depth == 0U) ||
        (osEE_spinlock_tasks[task].depth > OSEE_SPINLOCK_STACK_DEPTH)) {
        return E_OS_SPINLOCK;
    }
    last = osEE_spinlock_tasks[task].stack[osEE_spinlock_tasks[task].depth - 1U];
    if (last != id) {
        return E_OS_SPINLOCK;
    }

    --osEE_spinlock_tasks[task].depth;
    osEE_spinlock_tasks[task].stack[osEE_spinlock_tasks[task].depth] = INVALID_SPINLOCK;

    if (spinlock->nesting > 1U) {
        --spinlock->nesting;
        return E_OK;
    }

    if (osEE_spinlock_tasks[task].depth == 0U) {
#if (defined(OSEE_HAS_TIMING_PROTECTION))
        (void)osEE_tp_unlock(task);
#endif /* OSEE_HAS_TIMING_PROTECTION */
    }
    spinlock->nesting = 0U;
    spinlock->owner = 0xFFFFFFFFUL;
    Bmc_ThreadFence();
    (void)Bmc_Exchange_32(&spinlock->lock, 0U);
#if (defined(OSEE_HAS_ARTI))
    osEE_arti_record_event(ARTI_EVENT_RESOURCE_RELEASE, (uint16_t)id,
                           (uint16_t)task, 0U);
#endif /* OSEE_HAS_ARTI */
    return E_OK;
}

TaskType osEE_spinlock_get_owner(SpinlockIdType id)
{
    if (id >= (SpinlockIdType)OSEE_SPINLOCK_NUMBER) {
        return 0xFFFFU;
    }
    return (TaskType)osEE_spinlocks[id].owner;
}

SpinlockIdType osEE_spinlock_get_last(TaskType task)
{
    if ((task >= (TaskType)OSEE_TASK_NUMBER) ||
        (osEE_spinlock_tasks[task].depth == 0U)) {
        return INVALID_SPINLOCK;
    }
    return osEE_spinlock_tasks[task].stack[osEE_spinlock_tasks[task].depth - 1U];
}

FUNC(StatusType, OS_CODE)
  GetSpinlock
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
)
{
  return osEE_get_spinlock(SpinlockId, osEE_get_curr_task()->tid);
}

FUNC(StatusType, OS_CODE)
  ReleaseSpinlock
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
)
{
  return osEE_release_spinlock(SpinlockId, osEE_get_curr_task()->tid);
}

FUNC(StatusType, OS_CODE)
  TryToGetSpinlock
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId,
  P2VAR(TryToGetSpinlockType, AUTOMATIC, OS_APPL_DATA) Success
)
{
  StatusType ret;

  if (Success == NULL) {
    return E_OS_ID;
  }

  ret = osEE_try_get_spinlock(SpinlockId, osEE_get_curr_task()->tid);
  *Success = (ret == E_OK) ? TRY_TO_GET_SPINLOCK_SUCCESS
                           : TRY_TO_GET_SPINLOCK_BUSY;
  return ret;
}

#endif /* OSEE_HAS_SPINLOCKS */
