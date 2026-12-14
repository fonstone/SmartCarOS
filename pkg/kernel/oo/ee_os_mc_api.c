/**
 * @file    ee_os_mc_api.c
 * @brief   Public API wrapper layer for Multicore startup/shutdown services.
 */

#include "ee_os_mc_api.h"
#include "ee_os_mc_kernel.h"

#if (!defined(OSEE_SINGLECORE))

FUNC(StatusType, OS_CODE) OSEE_WRAP(McStartCore)
(
  VAR(CoreIdType, AUTOMATIC) CoreID,
  P2VAR(StatusType, AUTOMATIC, OS_APPL_DATA) Status
)
{
  return osEE_oo_McStartCore(CoreID, Status);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(McStartNonAutosarCore)
(
  VAR(CoreIdType, AUTOMATIC) CoreID
)
{
  return osEE_oo_McStartNonAutosarCore(CoreID);
}

FUNC(uint8_t, OS_CODE) OSEE_WRAP(McGetNumberOfActivatedCores)
(
  void
)
{
  return osEE_oo_McGetNumberOfActivatedCores();
}

FUNC(void, OS_CODE) OSEE_WRAP(McShutdownAllCores)
(
  VAR(StatusType, AUTOMATIC) Error
)
{
  osEE_oo_McShutdownAllCores(Error);
}

#endif /* !defined(OSEE_SINGLECORE) */
