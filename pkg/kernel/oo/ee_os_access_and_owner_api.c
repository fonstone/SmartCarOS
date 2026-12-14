/**
 * @file    ee_os_access_and_owner_api.c
 * @brief   Public API wrapper layer for Object access and ownership checks.
 */

#include "ee_os_access_and_owner_api.h"
#include "ee_os_access_and_owner_kernel.h"

#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(StatusType, OS_CODE) OSEE_WRAP(AccessAndOwnerCheckObjectAccess)
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC) Object,
  VAR(AccessType, AUTOMATIC) Access
)
{
  return osEE_oo_AccessAndOwnerCheckObjectAccess(Application, Object, Access);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(AccessAndOwnerCheckObjectOwnership)
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC) Object
)
{
  return osEE_oo_AccessAndOwnerCheckObjectOwnership(Application, Object);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(AccessAndOwnerCheckTaskMemoryAccess)
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(MemoryStartAddressType, AUTOMATIC) Address,
  VAR(MemorySizeType, AUTOMATIC) Size,
  VAR(AccessType, AUTOMATIC) Access
)
{
  return osEE_oo_AccessAndOwnerCheckTaskMemoryAccess(TaskID, Address, Size, Access);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(AccessAndOwnerCheckISRMemoryAccess)
(
  VAR(ISRType, AUTOMATIC) ISRID,
  VAR(MemoryStartAddressType, AUTOMATIC) Address,
  VAR(MemorySizeType, AUTOMATIC) Size,
  VAR(AccessType, AUTOMATIC) Access
)
{
  return osEE_oo_AccessAndOwnerCheckISRMemoryAccess(ISRID, Address, Size, Access);
}

FUNC(ApplicationType, OS_CODE) OSEE_WRAP(AccessAndOwnerGetApplicationID)
(
  VAR(TaskType, AUTOMATIC) TaskID
)
{
  return osEE_oo_AccessAndOwnerGetApplicationID(TaskID);
}

FUNC(ApplicationType, OS_CODE) OSEE_WRAP(AccessAndOwnerGetCurrentApplicationID)
(
  void
)
{
  return osEE_oo_AccessAndOwnerGetCurrentApplicationID();
}

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */
