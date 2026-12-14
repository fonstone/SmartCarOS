/**
 * @file    ee_os_protection_hook_api.h
 * @brief   Public API wrapper layer for Protection hook and protection error aggregation.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_PROTECTION_HOOK_API_H
#define OSEE_OS_PROTECTION_HOOK_API_H

#include "ee_os_protection_hook_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(void, OS_CODE) OSEE_WRAP(ProtectionHookInit)
(
  void
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(ProtectionHookReport)
(
  VAR(StatusType, AUTOMATIC) error
);

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */

#endif /* OSEE_OS_PROTECTION_HOOK_API_H */
