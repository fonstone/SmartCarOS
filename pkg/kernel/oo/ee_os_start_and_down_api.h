/**
 * @file    ee_os_start_and_down_api.h
 * @brief   Public API wrapper layer for OS start and shutdown services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_START_AND_DOWN_API_H
#define OSEE_OS_START_AND_DOWN_API_H

#include "ee_os_start_and_down_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

FUNC(StatusType, OS_CODE) OSEE_WRAP(StartAndDownStartOS)
(
  VAR(AppModeType, AUTOMATIC) Mode
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(StartAndDownShutdownOS)
(
  VAR(StatusType, AUTOMATIC) Error
);

FUNC(AppModeType, OS_CODE) OSEE_WRAP(StartAndDownGetActiveApplicationMode)
(
  void
);

#endif /* OSEE_OS_START_AND_DOWN_API_H */
