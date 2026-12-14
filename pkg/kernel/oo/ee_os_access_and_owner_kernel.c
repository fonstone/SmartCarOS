/**
 * @file    ee_os_access_and_owner_kernel.c
 * @brief   Kernel behaviour layer for Object access and ownership checks.
 */

#include "ee_os_access_and_owner_kernel.h"
#include "ee_os_access_and_owner_api.h"
#include "ee_oo_protection.h"


#if ((defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)))

FUNC(StatusType, OS_CODE) osEE_oo_AccessAndOwnerCheckObjectAccess
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC) Object,
  VAR(AccessType, AUTOMATIC) Access
)
{
  return CheckObjectAccess(Application, Object, Access);
}

FUNC(StatusType, OS_CODE) osEE_oo_AccessAndOwnerCheckObjectOwnership
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC) Object
)
{
  return CheckObjectOwnership(Application, Object);
}

FUNC(StatusType, OS_CODE) osEE_oo_AccessAndOwnerCheckTaskMemoryAccess
(
  VAR(TaskType, AUTOMATIC) TaskID,
  VAR(MemoryStartAddressType, AUTOMATIC) Address,
  VAR(MemorySizeType, AUTOMATIC) Size,
  VAR(AccessType, AUTOMATIC) Access
)
{
  return CheckTaskMemoryAccess(TaskID, Address, Size, Access);
}

FUNC(StatusType, OS_CODE) osEE_oo_AccessAndOwnerCheckISRMemoryAccess
(
  VAR(ISRType, AUTOMATIC) ISRID,
  VAR(MemoryStartAddressType, AUTOMATIC) Address,
  VAR(MemorySizeType, AUTOMATIC) Size,
  VAR(AccessType, AUTOMATIC) Access
)
{
  return CheckISRMemoryAccess(ISRID, Address, Size, Access);
}

FUNC(ApplicationType, OS_CODE) osEE_oo_AccessAndOwnerGetApplicationID
(
  VAR(TaskType, AUTOMATIC) TaskID
)
{
  return GetApplicationID(TaskID);
}

FUNC(ApplicationType, OS_CODE) osEE_oo_AccessAndOwnerGetCurrentApplicationID
(
  void
)
{
  return GetCurrentApplicationID();
}

#endif /* (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION)) */
