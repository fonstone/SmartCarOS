/**
 * @file    ee_hc32f4xx_soc.h
 * @brief   HC32F4xx SoC register bases.
 */

#ifndef OSEE_HC32F4XX_SOC_H
#define OSEE_HC32F4XX_SOC_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_HC32F4XX)

#include "ee_platform_types.h"
#include "ee_hal.h"
#include "ee_cortex_m_soc_override.h"

#define OSEE_HC32F4XX_PWC_BASE          0x40001000UL
#define OSEE_HC32F4XX_PWC_FCG2          (OSEE_HC32F4XX_PWC_BASE + 0x08UL)
#define OSEE_HC32F4XX_PWC_RST           (OSEE_HC32F4XX_PWC_BASE + 0x00UL)

#define OSEE_HC32F4XX_TIM6U1_BASE       0x40092000UL
#define OSEE_HC32F4XX_TIM6U2_BASE       0x40092100UL
#define OSEE_HC32F4XX_TIM6U3_BASE       0x40092200UL
#define OSEE_HC32F4XX_TIM6U4_BASE       0x40092300UL

#define OSEE_HC32F4XX_TIM_CNT_OFFSET    0x00UL
#define OSEE_HC32F4XX_TIM_ARR_OFFSET    0x04UL
#define OSEE_HC32F4XX_TIM_CR_OFFSET     0x08UL
#define OSEE_HC32F4XX_TIM_IRQ_OFFSET    0x0CUL

#define OSEE_HC32F4XX_PWC_FCG2_TIM6U(n) (1UL << ((uint32_t)(n) + 8U))

void osEE_hc32f4xx_pwc_init(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_HC32F4XX_SOC_H */
