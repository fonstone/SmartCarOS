/**
 * @file    ee_os_resource_api.h
 * @brief   Public API wrapper layer for Resource ceiling protocol services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_RESOURCE_API_H
#define OSEE_OS_RESOURCE_API_H

#include "ee_os_resource_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if (defined(OSEE_HAS_RESOURCES))

FUNC(StatusType, OS_CODE) OSEE_WRAP(ResourceGetResource)
(
  VAR(ResourceType, AUTOMATIC) ResID
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(ResourceReleaseResource)
(
  VAR(ResourceType, AUTOMATIC) ResID
);

#endif /* defined(OSEE_HAS_RESOURCES) */

#endif /* OSEE_OS_RESOURCE_API_H */
