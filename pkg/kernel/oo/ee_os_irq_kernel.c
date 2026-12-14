/**
 * @file    ee_os_irq_kernel.c
 * @brief   Kernel behaviour layer for Interrupt source control services.
 */

#include "ee_os_irq_kernel.h"
#include "ee_os_irq_api.h"
#include "ee_oo_api_osek.h"


FUNC(void, OS_CODE) osEE_oo_IrqDisableAllInterrupts
(
  void
)
{
  DisableAllInterrupts();
}

FUNC(void, OS_CODE) osEE_oo_IrqEnableAllInterrupts
(
  void
)
{
  EnableAllInterrupts();
}

FUNC(void, OS_CODE) osEE_oo_IrqSuspendAllInterrupts
(
  void
)
{
  SuspendAllInterrupts();
}

FUNC(void, OS_CODE) osEE_oo_IrqResumeAllInterrupts
(
  void
)
{
  ResumeAllInterrupts();
}

FUNC(void, OS_CODE) osEE_oo_IrqSuspendOSInterrupts
(
  void
)
{
  SuspendOSInterrupts();
}

FUNC(void, OS_CODE) osEE_oo_IrqResumeOSInterrupts
(
  void
)
{
  ResumeOSInterrupts();
}

FUNC(ISRType, OS_CODE) osEE_oo_IrqGetISRID
(
  void
)
{
  return GetISRID();
}
