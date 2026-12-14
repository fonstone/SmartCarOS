/**
 * @file    ee_os_spinlock_kernel.c
 * @brief   Kernel behaviour layer for AUTOSAR multicore spinlock services.
 */

#include "ee_os_spinlock_kernel.h"
#include "ee_os_spinlock_api.h"
#include "ee_oo_spinlock.h"


#if (defined(OSEE_HAS_SPINLOCKS))

FUNC(StatusType, OS_CODE) osEE_oo_SpinlockGetSpinlock
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
)
{
  return GetSpinlock(SpinlockId);
}

FUNC(StatusType, OS_CODE) osEE_oo_SpinlockReleaseSpinlock
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
)
{
  return ReleaseSpinlock(SpinlockId);
}

FUNC(StatusType, OS_CODE) osEE_oo_SpinlockTryToGetSpinlock
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId,
  P2VAR(TryToGetSpinlockType, AUTOMATIC, OS_APPL_DATA) Success
)
{
  return TryToGetSpinlock(SpinlockId, Success);
}

#endif /* defined(OSEE_HAS_SPINLOCKS) */
