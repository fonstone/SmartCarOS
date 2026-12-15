/**
 * @file    ee_cortex_m_soc_init.c
 * @brief   HC32F4xx clock, PWC peripheral gating and timer init.
 */

#include "ee_internal.h"
#include "ee_hc32f4xx_soc.h"
#include "ee_cortex_m_tim_soc_internal.h"
#include "ee_cortex_m_soc_override.h"

#if defined(OS_EE_ARCH_CORTEX_M_HC32F4XX)

void osEE_hc32f4xx_pwc_init(void)
{
    /* Enable the FCG2 peripheral clock domains used by TIM6U1-U4. */
    OSEE_CORTEX_M_REG32(OSEE_HC32F4XX_PWC_FCG2) |=
        OSEE_HC32F4XX_PWC_FCG2_TIM6U(0U) |
        OSEE_HC32F4XX_PWC_FCG2_TIM6U(1U) |
        OSEE_HC32F4XX_PWC_FCG2_TIM6U(2U) |
        OSEE_HC32F4XX_PWC_FCG2_TIM6U(3U);
    OSEE_CORTEX_M_REG32(OSEE_HC32F4XX_PWC_RST) &= ~0x00000001UL;
}

void osEE_cortex_m_soc_init(void)
{
    osEE_hc32f4xx_pwc_init();
    osEE_hc32f4xx_tim_init();
#if (defined(OSTICKDURATION)) || (defined(OSEE_HAS_SYSTEM_TIMER))
    osEE_hc32f4xx_tim_system_timer_init();
#endif
    osEE_cortex_m_set_vtor((uintptr_t)&__isr_vector);
}
#else
#error Unsupported SOC!
#endif
