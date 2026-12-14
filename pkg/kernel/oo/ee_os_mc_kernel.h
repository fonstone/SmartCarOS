/**
 * @file    ee_os_mc_kernel.h
 * @brief   Kernel behaviour layer prototypes for Multicore startup/shutdown services.
 */

#ifndef OSEE_OS_MC_KERNEL_H
#define OSEE_OS_MC_KERNEL_H

#include "ee_os_mc_types_kernel.h"

#if (!defined(OSEE_SINGLECORE))

FUNC(StatusType, OS_CODE) osEE_oo_McStartCore
(
  VAR(CoreIdType, AUTOMATIC) CoreID,
  P2VAR(StatusType, AUTOMATIC, OS_APPL_DATA) Status
);

FUNC(StatusType, OS_CODE) osEE_oo_McStartNonAutosarCore
(
  VAR(CoreIdType, AUTOMATIC) CoreID
);

FUNC(uint8_t, OS_CODE) osEE_oo_McGetNumberOfActivatedCores
(
  void
);

FUNC(void, OS_CODE) osEE_oo_McShutdownAllCores
(
  VAR(StatusType, AUTOMATIC) Error
);

#endif /* !defined(OSEE_SINGLECORE) */

#endif /* OSEE_OS_MC_KERNEL_H */
