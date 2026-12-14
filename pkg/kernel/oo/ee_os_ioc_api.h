/**
 * @file    ee_os_ioc_api.h
 * @brief   Public API wrapper layer for Inter-OS-Application Communication services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_IOC_API_H
#define OSEE_OS_IOC_API_H

#include "ee_os_ioc_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if (defined(OSEE_HAS_IOC))

FUNC(StatusType, OS_CODE) OSEE_WRAP(IocSend)
(
  IocChannelType channel,
  const void *data,
  uint16_t length
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(IocReceive)
(
  IocChannelType channel,
  void *data,
  uint16_t capacity,
  uint16_t *length
);

#endif /* defined(OSEE_HAS_IOC) */

#endif /* OSEE_OS_IOC_API_H */
