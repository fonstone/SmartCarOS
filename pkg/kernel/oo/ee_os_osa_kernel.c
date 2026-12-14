/**
 * @file    ee_os_osa_kernel.c
 * @brief   Kernel behaviour layer for OS-Application lifecycle and trusted functions.
 */

#include "ee_os_osa_kernel.h"
#include "ee_os_osa_api.h"
#include "ee_oo_protection.h"


#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(ApplicationType, OS_CODE) osEE_oo_OsaGetApplicationID
(
  VAR(TaskType, AUTOMATIC) TaskID
)
{
  return GetApplicationID(TaskID);
}

FUNC(ApplicationType, OS_CODE) osEE_oo_OsaGetCurrentApplicationID
(
  void
)
{
  return GetCurrentApplicationID();
}

FUNC(StatusType, OS_CODE) osEE_oo_OsaTerminateApplication
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(RestartType, AUTOMATIC) RestartOption
)
{
  return TerminateApplication(Application, RestartOption);
}

FUNC(StatusType, OS_CODE) osEE_oo_OsaAllowAccess
(
  void
)
{
  return AllowAccess();
}

FUNC(StatusType, OS_CODE) osEE_oo_OsaCallTrustedFunction
(
  VAR(TrustedFunctionIndexType, AUTOMATIC) FunctionIndex,
  VAR(TrustedFunctionParameterRefType, AUTOMATIC) FunctionParams
)
{
  return CallTrustedFunction(FunctionIndex, FunctionParams);
}

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */
