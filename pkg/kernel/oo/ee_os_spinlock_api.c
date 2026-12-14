/**
 * @file    ee_os_spinlock_api.c
 * @brief   Public API wrapper layer for AUTOSAR multicore spinlock services.
 */

#include "ee_os_spinlock_api.h"
#include "ee_os_spinlock_kernel.h"

#if (defined(OSEE_HAS_SPINLOCKS))

FUNC(StatusType, OS_CODE) OSEE_WRAP(SpinlockGetSpinlock)
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
)
{
  return osEE_oo_SpinlockGetSpinlock(SpinlockId);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(SpinlockReleaseSpinlock)
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
)
{
  return osEE_oo_SpinlockReleaseSpinlock(SpinlockId);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(SpinlockTryToGetSpinlock)
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId,
  P2VAR(TryToGetSpinlockType, AUTOMATIC, OS_APPL_DATA) Success
)
{
  return osEE_oo_SpinlockTryToGetSpinlock(SpinlockId, Success);
}

#endif /* defined(OSEE_HAS_SPINLOCKS) */
