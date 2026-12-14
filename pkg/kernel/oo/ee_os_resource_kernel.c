/**
 * @file    ee_os_resource_kernel.c
 * @brief   Kernel behaviour layer for Resource ceiling protocol services.
 */

#include "ee_os_resource_kernel.h"
#include "ee_os_resource_api.h"
#include "ee_oo_api_osek.h"


#if (defined(OSEE_HAS_RESOURCES))

FUNC(StatusType, OS_CODE) osEE_oo_ResourceGetResource
(
  VAR(ResourceType, AUTOMATIC) ResID
)
{
  return GetResource(ResID);
}

FUNC(StatusType, OS_CODE) osEE_oo_ResourceReleaseResource
(
  VAR(ResourceType, AUTOMATIC) ResID
)
{
  return ReleaseResource(ResID);
}

#endif /* defined(OSEE_HAS_RESOURCES) */
