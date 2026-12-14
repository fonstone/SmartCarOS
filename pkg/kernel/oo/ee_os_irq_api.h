/**
 * @file    ee_os_irq_api.h
 * @brief   Public API wrapper layer for Interrupt source control services.
 *
 * Public symbols go through OSEE_WRAP() -> osEE_<Obj><Service>_implement
 * -> osEE_oo_<Obj><Service>.  Feature gates keep optional objects
 * completely out of the build when their OSEE_HAS_* switch is off.
 */

#ifndef OSEE_OS_IRQ_API_H
#define OSEE_OS_IRQ_API_H

#include "ee_os_irq_types_api.h"

#ifndef OSEE_WRAP
#define OSEE_WRAP(api) osEE_##api##_implement
#endif

FUNC(void, OS_CODE) OSEE_WRAP(IrqDisableAllInterrupts)
(
  void
);

FUNC(void, OS_CODE) OSEE_WRAP(IrqEnableAllInterrupts)
(
  void
);

FUNC(void, OS_CODE) OSEE_WRAP(IrqSuspendAllInterrupts)
(
  void
);

FUNC(void, OS_CODE) OSEE_WRAP(IrqResumeAllInterrupts)
(
  void
);

FUNC(void, OS_CODE) OSEE_WRAP(IrqSuspendOSInterrupts)
(
  void
);

FUNC(void, OS_CODE) OSEE_WRAP(IrqResumeOSInterrupts)
(
  void
);

FUNC(ISRType, OS_CODE) OSEE_WRAP(IrqGetISRID)
(
  void
);

#endif /* OSEE_OS_IRQ_API_H */
