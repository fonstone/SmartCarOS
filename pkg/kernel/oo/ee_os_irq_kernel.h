/**
 * @file    ee_os_irq_kernel.h
 * @brief   Kernel behaviour layer prototypes for Interrupt source control services.
 */

#ifndef OSEE_OS_IRQ_KERNEL_H
#define OSEE_OS_IRQ_KERNEL_H

#include "ee_os_irq_types_kernel.h"

FUNC(void, OS_CODE) osEE_oo_IrqDisableAllInterrupts
(
  void
);

FUNC(void, OS_CODE) osEE_oo_IrqEnableAllInterrupts
(
  void
);

FUNC(void, OS_CODE) osEE_oo_IrqSuspendAllInterrupts
(
  void
);

FUNC(void, OS_CODE) osEE_oo_IrqResumeAllInterrupts
(
  void
);

FUNC(void, OS_CODE) osEE_oo_IrqSuspendOSInterrupts
(
  void
);

FUNC(void, OS_CODE) osEE_oo_IrqResumeOSInterrupts
(
  void
);

FUNC(ISRType, OS_CODE) osEE_oo_IrqGetISRID
(
  void
);

#endif /* OSEE_OS_IRQ_KERNEL_H */
