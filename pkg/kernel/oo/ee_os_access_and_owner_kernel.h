/**
 * @file    ee_os_access_and_owner_kernel.h
 * @brief   Kernel behaviour layer prototypes for Object access and ownership checks.
 */

#ifndef OSEE_OS_ACCESS_AND_OWNER_KERNEL_H
#define OSEE_OS_ACCESS_AND_OWNER_KERNEL_H

#include "ee_os_access_and_owner_types_kernel.h"

#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(StatusType, OS_CODE) osEE_oo_AccessAndOwnerCheckObjectAccess
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC) Object,
  VAR(AccessType, AUTOMATIC) Access
);

FUNC(StatusType, OS_CODE) osEE_oo_AccessAndOwnerCheckObjectOwnership
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC) Object
);

FUNC(StatusType, OS_CODE) osEE_oo_AccessAndOwnerCheckTaskMemoryAccess
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(MemoryStartAddressType, AUTOMATIC) Address,
  VAR(MemorySizeType, AUTOMATIC) Size,
  VAR(AccessType, AUTOMATIC) Access
);

FUNC(StatusType, OS_CODE) osEE_oo_AccessAndOwnerCheckISRMemoryAccess
(
  VAR(ISRType, AUTOMATIC) ISRID,
  VAR(MemoryStartAddressType, AUTOMATIC) Address,
  VAR(MemorySizeType, AUTOMATIC) Size,
  VAR(AccessType, AUTOMATIC) Access
);

FUNC(ApplicationType, OS_CODE) osEE_oo_AccessAndOwnerGetApplicationID
(
  VAR(TaskType, AUTOMATIC) TaskID
);

FUNC(ApplicationType, OS_CODE) osEE_oo_AccessAndOwnerGetCurrentApplicationID
(
  void
);

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */

#endif /* OSEE_OS_ACCESS_AND_OWNER_KERNEL_H */
