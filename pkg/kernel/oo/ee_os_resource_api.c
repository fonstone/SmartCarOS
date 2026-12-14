/**
 * @file    ee_os_resource_api.c
 * @brief   Public API wrapper layer for Resource ceiling protocol services.
 */

#include "ee_os_resource_api.h"
#include "ee_os_resource_kernel.h"

#if (defined(OSEE_HAS_RESOURCES))

FUNC(StatusType, OS_CODE) OSEE_WRAP(ResourceGetResource)
(
  VAR(ResourceType, AUTOMATIC) ResID
)
{
  return osEE_oo_ResourceGetResource(ResID);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(ResourceReleaseResource)
(
  VAR(ResourceType, AUTOMATIC) ResID
)
{
  return osEE_oo_ResourceReleaseResource(ResID);
}

#endif /* defined(OSEE_HAS_RESOURCES) */
