/**
 * @file    ee_os_spinlock_api.h
 * @brief   Public API wrapper layer for AUTOSAR multicore spinlock services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_SPINLOCK_API_H
#define OSEE_OS_SPINLOCK_API_H

#include "ee_os_spinlock_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if (defined(OSEE_HAS_SPINLOCKS))

FUNC(StatusType, OS_CODE) OSEE_WRAP(SpinlockGetSpinlock)
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(SpinlockReleaseSpinlock)
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(SpinlockTryToGetSpinlock)
(
  VAR(SpinlockIdType, AUTOMATIC) SpinlockId,
  P2VAR(TryToGetSpinlockType, AUTOMATIC, OS_APPL_DATA) Success
);

#endif /* defined(OSEE_HAS_SPINLOCKS) */

#endif /* OSEE_OS_SPINLOCK_API_H */
