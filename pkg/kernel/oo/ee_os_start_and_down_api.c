/**
 * @file    ee_os_start_and_down_api.c
 * @brief   Public API wrapper layer for OS start and shutdown services.
 */

#include "ee_os_start_and_down_api.h"
#include "ee_os_start_and_down_kernel.h"

FUNC(StatusType, OS_CODE) OSEE_WRAP(StartAndDownStartOS)
(
  VAR(AppModeType, AUTOMATIC) Mode
)
{
  return osEE_oo_StartAndDownStartOS(Mode);
}

FUNC(StatusType, OS_CODE) OSEE_WRAP(StartAndDownShutdownOS)
(
  VAR(StatusType, AUTOMATIC) Error
)
{
  return osEE_oo_StartAndDownShutdownOS(Error);
}

FUNC(AppModeType, OS_CODE) OSEE_WRAP(StartAndDownGetActiveApplicationMode)
(
  void
)
{
  return osEE_oo_StartAndDownGetActiveApplicationMode();
}
