/**
 * @file    ee_os_access_and_owner_api.h
 * @brief   Public API wrapper layer for Object access and ownership checks.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_ACCESS_AND_OWNER_API_H
#define OSEE_OS_ACCESS_AND_OWNER_API_H

#include "ee_os_access_and_owner_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(StatusType, OS_CODE) OSEE_WRAP(AccessAndOwnerCheckObjectAccess)
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC) Object,
  VAR(AccessType, AUTOMATIC) Access
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(AccessAndOwnerCheckObjectOwnership)
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC) Object
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(AccessAndOwnerCheckTaskMemoryAccess)
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(MemoryStartAddressType, AUTOMATIC) Address,
  VAR(MemorySizeType, AUTOMATIC) Size,
  VAR(AccessType, AUTOMATIC) Access
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(AccessAndOwnerCheckISRMemoryAccess)
(
  VAR(ISRType, AUTOMATIC) ISRID,
  VAR(MemoryStartAddressType, AUTOMATIC) Address,
  VAR(MemorySizeType, AUTOMATIC) Size,
  VAR(AccessType, AUTOMATIC) Access
);

FUNC(ApplicationType, OS_CODE) OSEE_WRAP(AccessAndOwnerGetApplicationID)
(
  VAR(TaskType, AUTOMATIC) TaskID
);

FUNC(ApplicationType, OS_CODE) OSEE_WRAP(AccessAndOwnerGetCurrentApplicationID)
(
  void
);

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */

#endif /* OSEE_OS_ACCESS_AND_OWNER_API_H */
