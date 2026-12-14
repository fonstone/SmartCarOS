/**
 * @file    ee_os_ioc_api.c
 * @brief   Public API wrapper layer for Inter-OS-Application Communication services.
 */

#include "ee_os_ioc_api.h"
#include "ee_os_ioc_kernel.h"

#if (defined(OSEE_HAS_IOC))

FUNC(StatusType, OS_CODE) OSEE_WRAP(IocSend)
(
  IocChannelType channel,
  const void *data,
  uint16_t length
)
{
  return osEE_oo_IocSend(channel, data, length);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(IocReceive)
(
  IocChannelType channel,
  void *data,
  uint16_t capacity,
  uint16_t *length
)
{
  return osEE_oo_IocReceive(channel, data, capacity, length);
}

#endif /* defined(OSEE_HAS_IOC) */
