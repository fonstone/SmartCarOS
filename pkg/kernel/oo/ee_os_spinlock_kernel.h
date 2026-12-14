/**
 * @file    ee_os_spinlock_kernel.h
 * @brief   Kernel behaviour layer prototypes for AUTOSAR multicore spinlock services.
 */

#ifndef OSEE_OS_SPINLOCK_KERNEL_H
#define OSEE_OS_SPINLOCK_KERNEL_H

#include "ee_os_spinlock_types_kernel.h"

#if (defined(OSEE_HAS_SPINLOCKS))

FUNC(StatusType, OS_CODE) osEE_oo_SpinlockGetSpinlock
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
);

FUNC(StatusType, OS_CODE) osEE_oo_SpinlockReleaseSpinlock
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
);

FUNC(StatusType, OS_CODE) osEE_oo_SpinlockTryToGetSpinlock
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId,
  P2VAR(TryToGetSpinlockType, AUTOMATIC, OS_APPL_DATA) Success
);

#endif /* defined(OSEE_HAS_SPINLOCKS) */

#endif /* OSEE_OS_SPINLOCK_KERNEL_H */
