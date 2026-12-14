/**
 * @file    ee_os_mc_kernel.c
 * @brief   Kernel behaviour layer for Multicore startup/shutdown services.
 */

#include "ee_os_mc_kernel.h"
#include "ee_os_mc_api.h"
#include "ee_oo_multicore.h"


#if (!defined(OSEE_SINGLECORE))

FUNC(StatusType, OS_CODE) osEE_oo_McStartCore
(
  VAR(CoreIdType, AUTOMATIC) CoreID,
  P2VAR(StatusType, AUTOMATIC, OS_APPL_DATA) Status
)
{
  return StartCore(CoreID, Status);
}

FUNC(StatusType, OS_CODE) osEE_oo_McStartNonAutosarCore
(
  VAR(CoreIdType, AUTOMATIC) CoreID
)
{
  return StartNonAutosarCore(CoreID);
}

FUNC(uint8_t, OS_CODE) osEE_oo_McGetNumberOfActivatedCores
(
  void
)
{
  return GetNumberOfActivatedCores();
}

FUNC(void, OS_CODE) osEE_oo_McShutdownAllCores
(
  VAR(StatusType, AUTOMATIC) Error
)
{
  ShutdownAllCores(Error);
}

#endif /* !defined(OSEE_SINGLECORE) */
