/**
 * @file    ee_os_irq_api.c
 * @brief   Public API wrapper layer for Interrupt source control services.
 */

#include "ee_os_irq_api.h"
#include "ee_os_irq_kernel.h"

FUNC(void, OS_CODE) OSEE_WRAP(IrqDisableAllInterrupts)
(
  void
)
{
  osEE_oo_IrqDisableAllInterrupts();
}

FUNC(void, OS_CODE) OSEE_WRAP(IrqEnableAllInterrupts)
(
  void
)
{
  osEE_oo_IrqEnableAllInterrupts();
}

FUNC(void, OS_CODE) OSEE_WRAP(IrqSuspendAllInterrupts)
(
  void
)
{
  osEE_oo_IrqSuspendAllInterrupts();
}

FUNC(void, OS_CODE) OSEE_WRAP(IrqResumeAllInterrupts)
(
  void
)
{
  osEE_oo_IrqResumeAllInterrupts();
}

FUNC(void, OS_CODE) OSEE_WRAP(IrqSuspendOSInterrupts)
(
  void
)
{
  osEE_oo_IrqSuspendOSInterrupts();
}

FUNC(void, OS_CODE) OSEE_WRAP(IrqResumeOSInterrupts)
(
  void
)
{
  osEE_oo_IrqResumeOSInterrupts();
}

FUNC(ISRType, OS_CODE) OSEE_WRAP(IrqGetISRID)
(
  void
)
{
  return osEE_oo_IrqGetISRID();
}
