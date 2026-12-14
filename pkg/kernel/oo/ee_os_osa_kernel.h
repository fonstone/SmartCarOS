/**
 * @file    ee_os_osa_kernel.h
 * @brief   Kernel behaviour layer prototypes for OS-Application lifecycle and trusted functions.
 */

#ifndef OSEE_OS_OSA_KERNEL_H
#define OSEE_OS_OSA_KERNEL_H

#include "ee_os_osa_types_kernel.h"

#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(ApplicationType, OS_CODE) osEE_oo_OsaGetApplicationID
(
  VAR(TaskType, AUTOMATIC) TaskID
);

FUNC(ApplicationType, OS_CODE) osEE_oo_OsaGetCurrentApplicationID
(
  void
);

FUNC(StatusType, OS_CODE) osEE_oo_OsaTerminateApplication
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(RestartType, AUTOMATIC) RestartOption
);

FUNC(StatusType, OS_CODE) osEE_oo_OsaAllowAccess
(
  void
);

FUNC(StatusType, OS_CODE) osEE_oo_OsaCallTrustedFunction
(
  VAR(TrustedFunctionIndexType, AUTOMATIC) FunctionIndex,
  VAR(TrustedFunctionParameterRefType, AUTOMATIC) FunctionParams
);

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */

#endif /* OSEE_OS_OSA_KERNEL_H */
