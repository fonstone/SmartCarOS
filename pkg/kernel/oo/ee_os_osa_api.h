/**
 * @file    ee_os_osa_api.h
 * @brief   Public API wrapper layer for OS-Application lifecycle and trusted functions.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_OSA_API_H
#define OSEE_OS_OSA_API_H

#include "ee_os_osa_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(ApplicationType, OS_CODE) OSEE_WRAP(OsaGetApplicationID)
(
  VAR(TaskType, AUTOMATIC) TaskID
);

FUNC(ApplicationType, OS_CODE) OSEE_WRAP(OsaGetCurrentApplicationID)
(
  void
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(OsaTerminateApplication)
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(RestartType, AUTOMATIC) RestartOption
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(OsaAllowAccess)
(
  void
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(OsaCallTrustedFunction)
(
  VAR(TrustedFunctionIndexType, AUTOMATIC) FunctionIndex,
  VAR(TrustedFunctionParameterRefType, AUTOMATIC) FunctionParams
);

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */

#endif /* OSEE_OS_OSA_API_H */
