/**
 * @file    ee_mcu_irq.h
 * @brief   HC32F4xx interrupt vector map (TIM6U1-U4 focus).
 */

#ifndef OSEE_HC32F4XX_MCU_IRQ_H
#define OSEE_HC32F4XX_MCU_IRQ_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_HC32F4XX)

#include "ee_platform_types.h"

#define OSEE_HC32F4XX_IRQ_COUNT         240U
#define OSEE_HC32F4XX_TIM6U1_IRQ        48U
#define OSEE_HC32F4XX_TIM6U2_IRQ        49U
#define OSEE_HC32F4XX_TIM6U3_IRQ        50U
#define OSEE_HC32F4XX_TIM6U4_IRQ        51U
#define OSEE_HC32F4XX_UART0_IRQ         52U
#define OSEE_HC32F4XX_UART1_IRQ         53U
#define OSEE_HC32F4XX_GPIO_IRQ          54U

#define OSEE_HC32F4XX_TIM_SYSTEM_TIMER  OSEE_HC32F4XX_TIM6U1_IRQ

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_HC32F4XX_MCU_IRQ_H */
