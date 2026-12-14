/**
 * @file    ee_os_protection_hook_kernel.h
 * @brief   Kernel behaviour layer prototypes for Protection hook and protection error aggregation.
 */

#ifndef OSEE_OS_PROTECTION_HOOK_KERNEL_H
#define OSEE_OS_PROTECTION_HOOK_KERNEL_H

#include "ee_os_protection_hook_types_kernel.h"

#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(void, OS_CODE) osEE_oo_ProtectionHookInit
(
  void
);

FUNC(StatusType, OS_CODE) osEE_oo_ProtectionHookReport
(
  VAR(StatusType, AUTOMATIC) error
);

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */

#endif /* OSEE_OS_PROTECTION_HOOK_KERNEL_H */
