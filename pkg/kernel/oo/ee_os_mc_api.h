/**
 * @file    ee_os_mc_api.h
 * @brief   Public API wrapper layer for Multicore startup/shutdown services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_MC_API_H
#define OSEE_OS_MC_API_H

#include "ee_os_mc_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

#if (!defined(OSEE_SINGLECORE))

FUNC(StatusType, OS_CODE) OSEE_WRAP(McStartCore)
(
  VAR(CoreIdType, AUTOMATIC) CoreID,
  P2VAR(StatusType, AUTOMATIC, OS_APPL_DATA) Status
);

FUNC(StatusType, OS_CODE) OSEE_WRAP(McStartNonAutosarCore)
(
  VAR(CoreIdType, AUTOMATIC) CoreID
);

FUNC(uint8_t, OS_CODE) OSEE_WRAP(McGetNumberOfActivatedCores)
(
  void
);

FUNC(void, OS_CODE) OSEE_WRAP(McShutdownAllCores)
(
  VAR(StatusType, AUTOMATIC) Error
);

#endif /* !defined(OSEE_SINGLECORE) */

#endif /* OSEE_OS_MC_API_H */
