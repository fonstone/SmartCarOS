/**
 * @file    ee_os_protection_hook_kernel.c
 * @brief   Kernel behaviour layer for Protection hook and protection error aggregation.
 */

#include "ee_os_protection_hook_kernel.h"
#include "ee_os_protection_hook_api.h"
#include "ee_oo_protection.h"


#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(void, OS_CODE) osEE_oo_ProtectionHookInit
(
  void
)
{
  osEE_protection_init();
}

FUNC(StatusType, OS_CODE) osEE_oo_ProtectionHookReport
(
  VAR(StatusType, AUTOMATIC) error
)
{
  return osEE_ar_call_protection_error(error);
}

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */
