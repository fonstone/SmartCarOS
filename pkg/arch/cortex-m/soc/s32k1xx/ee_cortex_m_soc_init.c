/**
 * @file    ee_cortex_m_soc_init.c
 * @brief   NXP S32K1xx SoC platform initialization.
 */

#include "ee_internal.h"
#include "ee_s32k1xx_soc.h"
#include "ee_ftm_soc_internal.h"
#include "ee_cortex_m_wdog_soc_internal.h"
#include "ee_cortex_m_soc_override.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K1XX)

void osEE_s32k1xx_clock_init(void)
{
    /* SCG: select FIRC/SIRC/PLL defaults.  Board-specific values can be
     * overridden through the SoC override header. */
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_SCG_RCCR) = 0x01000000UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

void osEE_s32k1xx_power_init(void)
{
    /* Enable PCC clocks used by the system timer (FTM0). */
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_PCC_FTM0_BASE) |=
        OSEE_S32K1XX_PCC_CGC_BIT;
}

void osEE_cortex_m_soc_init(void)
{
    osEE_s32k1xx_clock_init();
    osEE_s32k1xx_power_init();
    osEE_s32k1xx_ftm_init();
    osEE_s32k1xx_wdog_init();
    osEE_cortex_m_set_vtor((uintptr_t)&__isr_vector);
}
#else
#error Unsupported SOC!
#endif
