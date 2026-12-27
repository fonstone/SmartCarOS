/**
 * @file    ee_os_protection_hook_api.c
 * @brief   Public API wrapper layer for Protection hook and protection error aggregation.
 */

#include "ee_os_protection_hook_api.h"
#include "ee_os_protection_hook_kernel.h"

#if defined(OSEE_HAS_PROTECTION_API)

FUNC(void, OS_CODE) OSEE_WRAP(ProtectionHookInit)
(
  void
)
{
  osEE_oo_ProtectionHookInit();
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(ProtectionHookReport)
(
  VAR(StatusType, AUTOMATIC) error
)
{
  return osEE_oo_ProtectionHookReport(error);
}

#endif /* OSEE_HAS_PROTECTION_API */
