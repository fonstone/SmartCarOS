/**
 * @file    ee_os_osa_api.c
 * @brief   Public API wrapper layer for OS-Application lifecycle and trusted functions.
 */

#include "ee_os_osa_api.h"
#include "ee_os_osa_kernel.h"

#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(ApplicationType, OS_CODE) OSEE_WRAP(OsaGetApplicationID)
(
  VAR(TaskType, AUTOMATIC) TaskID
)
{
  return osEE_oo_OsaGetApplicationID(TaskID);
}

FUNC(ApplicationType, OS_CODE) OSEE_WRAP(OsaGetCurrentApplicationID)
(
  void
)
{
  return osEE_oo_OsaGetCurrentApplicationID();
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(OsaTerminateApplication)
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(RestartType, AUTOMATIC) RestartOption
)
{
  return osEE_oo_OsaTerminateApplication(Application, RestartOption);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(OsaAllowAccess)
(
  void
)
{
  return osEE_oo_OsaAllowAccess();
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(OsaCallTrustedFunction)
(
  VAR(TrustedFunctionIndexType, AUTOMATIC) FunctionIndex,
  VAR(TrustedFunctionParameterRefType, AUTOMATIC) FunctionParams
)
{
  return osEE_oo_OsaCallTrustedFunction(FunctionIndex, FunctionParams);
}

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */
