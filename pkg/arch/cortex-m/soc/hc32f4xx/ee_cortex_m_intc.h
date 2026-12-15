/**
 * @file    ee_cortex_m_intc.h
 * @brief   HC32F4xx interrupt controller adaptation.
 */

#ifndef OSEE_HC32F4XX_INTC_H
#define OSEE_HC32F4XX_INTC_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_HC32F4XX)

#include "ee_platform_types.h"
#include "ee_cortex_m_irq.h"

#define OSEE_HC32F4XX_INTC_MAX_IRQ     240U

OSEE_STATIC_INLINE void osEE_hc32f4xx_intc_enable(OsEE_reg irqn)
{
    osEE_cortex_m_nvic_enable_irq(irqn);
}

OSEE_STATIC_INLINE void osEE_hc32f4xx_intc_disable(OsEE_reg irqn)
{
    osEE_cortex_m_nvic_disable_irq(irqn);
}

OSEE_STATIC_INLINE void osEE_hc32f4xx_intc_set_pri(OsEE_reg irqn,
                                                   OsEE_isr_prio priority)
{
    osEE_cortex_m_nvic_set_pri(irqn, priority);
}

OSEE_STATIC_INLINE void osEE_hc32f4xx_intc_clear_pending(OsEE_reg irqn)
{
    osEE_cortex_m_nvic_clear_pending(irqn);
}

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_HC32F4XX_INTC_H */
