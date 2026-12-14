/**
 * @file    ee_os_start_and_down_kernel.c
 * @brief   Kernel behaviour layer for OS start and shutdown services.
 */

#include "ee_os_start_and_down_kernel.h"
#include "ee_os_start_and_down_api.h"
#include "ee_oo_api_osek.h"


FUNC(StatusType, OS_CODE) osEE_oo_StartAndDownStartOS
(
  VAR(AppModeType, AUTOMATIC) Mode
)
{
  return StartOS(Mode);
}

FUNC(StatusType, OS_CODE) osEE_oo_StartAndDownShutdownOS
(
  VAR(StatusType, AUTOMATIC) Error
)
{
  return ShutdownOS(Error);
}

FUNC(AppModeType, OS_CODE) osEE_oo_StartAndDownGetActiveApplicationMode
(
  void
)
{
  return GetActiveApplicationMode();
}
