/**
 * @file    ee_mcu_irq.h
 * @brief   hi7xxx interrupt vector map.
 */

#ifndef OSEE_HI7XXX_MCU_IRQ_H
#define OSEE_HI7XXX_MCU_IRQ_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_HI7XXX)

#include "ee_platform_types.h"

#define OSEE_HI7XXX_IRQ_COUNT           240U
#define OSEE_HI7XXX_STM_IRQ             32U
#define OSEE_HI7XXX_WDT_IRQ             33U
#define OSEE_HI7XXX_UART0_IRQ           34U
#define OSEE_HI7XXX_UART1_IRQ           35U
#define OSEE_HI7XXX_GPIO0_IRQ           36U
#define OSEE_HI7XXX_GPIO1_IRQ           37U
#define OSEE_HI7XXX_DMA0_IRQ            38U
#define OSEE_HI7XXX_DMA1_IRQ            39U
#define OSEE_HI7XXX_TIMER0_IRQ          40U
#define OSEE_HI7XXX_TIMER1_IRQ          41U

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_HI7XXX_MCU_IRQ_H */
