/**
 * @file    ee_oo_spinlock.h
 * @brief   SmartCarOs 多核自旋锁（AUTOSAR GetSpinlock/ReleaseSpinlock）。
 *
 * 依赖 BMC 原子原语；按任务维护获取顺序（LIFO 校验，SWS_Os_00661）。
 * 仅当 OSEE_HAS_SPINLOCKS 打开时参与编译。
 */

#ifndef OSEE_OO_SPINLOCK_H
#define OSEE_OO_SPINLOCK_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_SPINLOCKS))

#ifndef OSEE_SPINLOCK_ID_TYPE
#define OSEE_SPINLOCK_ID_TYPE   VAR(OsEE_reg, TYPEDEF)
#endif
typedef OSEE_SPINLOCK_ID_TYPE SpinlockIdType;

#define INVALID_SPINLOCK        ((SpinlockIdType)-1)

/** @brief 最大自旋锁数。 */
#ifndef OSEE_SPINLOCK_NUMBER
#define OSEE_SPINLOCK_NUMBER    16U
#endif

/** @brief 自旋锁对象。 */
typedef struct OsEE_SpinlockType_tag {
    volatile uint32_t lock;      /**< 0=空闲，1=占用 */
    volatile uint32_t owner;     /**< 持有者任务 ID */
    volatile uint32_t nesting;   /**< 同任务重入计数 */
} OsEE_SpinlockType;

/** @brief TryToGetSpinlock 结果。 */
typedef uint8_t TryToGetSpinlockType;
#define TRY_TO_GET_SPINLOCK_SUCCESS ((TryToGetSpinlockType)0U)
#define TRY_TO_GET_SPINLOCK_BUSY    ((TryToGetSpinlockType)1U)

FUNC(StatusType, OS_CODE) GetSpinlock(SpinlockIdType SpinlockId);
FUNC(StatusType, OS_CODE) ReleaseSpinlock(SpinlockIdType SpinlockId);
FUNC(StatusType, OS_CODE) TryToGetSpinlock(SpinlockIdType SpinlockId,
                                           P2VAR(TryToGetSpinlockType, AUTOMATIC, OS_APPL_DATA) Success);

/** @brief 初始化全部自旋锁。 */
void osEE_spinlock_init(void);

/**
 * @brief  获取自旋锁（忙等）。
 * @return E_OK / E_OS_ID / E_OS_SPINLOCK。
 */
StatusType osEE_get_spinlock(SpinlockIdType id, TaskType task);

/**
 * @brief  尝试获取，不阻塞。
 */
StatusType osEE_try_get_spinlock(SpinlockIdType id, TaskType task);

/**
 * @brief  释放自旋锁（校验 LIFO 顺序）。
 */
StatusType osEE_release_spinlock(SpinlockIdType id, TaskType task);

/**
 * @brief  读取持有者。
 */
TaskType osEE_spinlock_get_owner(SpinlockIdType id);

/**
 * @brief  读取当前任务持有的锁栈顶。
 */
SpinlockIdType osEE_spinlock_get_last(TaskType task);

#endif /* OSEE_HAS_SPINLOCKS */

#endif /* OSEE_OO_SPINLOCK_H */
