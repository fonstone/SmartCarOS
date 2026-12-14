/**
 * @file    ee_os_ioc_kernel.h
 * @brief   Kernel behaviour layer prototypes for Inter-OS-Application Communication services.
 */

#ifndef OSEE_OS_IOC_KERNEL_H
#define OSEE_OS_IOC_KERNEL_H

#include "ee_os_ioc_types_kernel.h"

#if (defined(OSEE_HAS_IOC))

FUNC(StatusType, OS_CODE) osEE_oo_IocSend
(
  IocChannelType channel,
  const void *data,
  uint16_t length
);

FUNC(StatusType, OS_CODE) osEE_oo_IocReceive
(
  IocChannelType channel,
  void *data,
  uint16_t capacity,
  uint16_t *length
);

#endif /* defined(OSEE_HAS_IOC) */

#endif /* OSEE_OS_IOC_KERNEL_H */
