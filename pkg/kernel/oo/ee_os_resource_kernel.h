/**
 * @file    ee_os_resource_kernel.h
 * @brief   Kernel behaviour layer prototypes for Resource ceiling protocol services.
 */

#ifndef OSEE_OS_RESOURCE_KERNEL_H
#define OSEE_OS_RESOURCE_KERNEL_H

#include "ee_os_resource_types_kernel.h"

#if (defined(OSEE_HAS_RESOURCES))

FUNC(StatusType, OS_CODE) osEE_oo_ResourceGetResource
(
  VAR(ResourceType, AUTOMATIC) ResID
);

FUNC(StatusType, OS_CODE) osEE_oo_ResourceReleaseResource
(
  VAR(ResourceType, AUTOMATIC) ResID
);

#endif /* defined(OSEE_HAS_RESOURCES) */

#endif /* OSEE_OS_RESOURCE_KERNEL_H */
