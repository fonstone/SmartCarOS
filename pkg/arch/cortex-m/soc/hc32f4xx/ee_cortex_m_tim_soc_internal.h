/**
 * @file    ee_cortex_m_tim_soc_internal.h
 * @brief   HC32F4xx TIM6 system timer tables and driver.
 */

#ifndef OSEE_CORTEX_M_TIM_SOC_INTERNAL_H
#define OSEE_CORTEX_M_TIM_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_HC32F4XX)

#include "ee_platform_types.h"

#define OSEE_HC32F4XX_TIM6U_DEV_NUM    4U
#define OSEE_HC32F4XX_TIM6U_MAX_PERIOD 0xFFFFU

extern CONST(OsEE_reg, OS_CONST)
    osEE_tim6u_base_address[OSEE_HC32F4XX_TIM6U_DEV_NUM];
extern CONST(OsEE_reg, OS_CONST)
    osEE_tim6u_pwc_fcg2_mask[OSEE_HC32F4XX_TIM6U_DEV_NUM];
extern CONST(uint32_t, OS_CONST)
    osEE_tim6u_max_period[OSEE_HC32F4XX_TIM6U_DEV_NUM];

void osEE_hc32f4xx_tim_init(void);
OsEE_reg osEE_hc32f4xx_tim_get_base(uint8_t dev);
void osEE_hc32f4xx_tim_clock_enable(uint8_t dev);
void osEE_hc32f4xx_tim_set_period(uint8_t dev, uint32_t period);
void osEE_hc32f4xx_tim_system_timer_init(void);
void osEE_hc32f4xx_tim_system_timer_handler(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_CORTEX_M_TIM_SOC_INTERNAL_H */
