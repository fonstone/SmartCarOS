/**
 * @file    ee_os_start_and_down_kernel.h
 * @brief   Kernel behaviour layer prototypes for OS start and shutdown services.
 */

#ifndef OSEE_OS_START_AND_DOWN_KERNEL_H
#define OSEE_OS_START_AND_DOWN_KERNEL_H

#include "ee_os_start_and_down_types_kernel.h"

FUNC(StatusType, OS_CODE) osEE_oo_StartAndDownStartOS
(
  VAR(AppModeType, AUTOMATIC) Mode
);

FUNC(StatusType, OS_CODE) osEE_oo_StartAndDownShutdownOS
(
  VAR(StatusType, AUTOMATIC) Error
);

FUNC(AppModeType, OS_CODE) osEE_oo_StartAndDownGetActiveApplicationMode
(
  void
);

#endif /* OSEE_OS_START_AND_DOWN_KERNEL_H */
