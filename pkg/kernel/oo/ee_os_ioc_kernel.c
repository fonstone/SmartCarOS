/**
 * @file    ee_os_ioc_kernel.c
 * @brief   Kernel behaviour layer for Inter-OS-Application Communication services.
 */

#include "ee_os_ioc_kernel.h"
#include "ee_os_ioc_api.h"
#include "ee_oo_ioc.h"


#if (defined(OSEE_HAS_IOC))

FUNC(StatusType, OS_CODE) osEE_oo_IocSend
(
  IocChannelType channel,
  const void *data,
  uint16_t length
)
{
  return IocSend(channel, data, length);
}

FUNC(StatusType, OS_CODE) osEE_oo_IocReceive
(
  IocChannelType channel,
  void *data,
  uint16_t capacity,
  uint16_t *length
)
{
  return IocReceive(channel, data, capacity, length);
}

#endif /* defined(OSEE_HAS_IOC) */
