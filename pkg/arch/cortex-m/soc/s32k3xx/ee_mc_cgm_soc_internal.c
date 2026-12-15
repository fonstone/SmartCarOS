/**
 * @file    ee_mc_cgm_soc_internal.c
 * @brief   NXP S32K3xx MC_CGM FIRC/SIRC/PLL setup.
 */

#include "ee_internal.h"
#include "ee_mc_cgm_soc_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

void osEE_mc_cgm_pll_init(void)
{
    /* PLL lock/configure sequence is board-specific; defaults select FIRC. */
    OSEE_CORTEX_M_REG32(OSEE_S32K3XX_MC_CGM_MUX0_CSC) = 0x00000000UL;
}

void osEE_mc_cgm_init(void)
{
    OSEE_CORTEX_M_REG32(OSEE_S32K3XX_MC_CGM_SC_SS) = 0x00000001UL;
    OSEE_CORTEX_M_REG32(OSEE_S32K3XX_MC_CGM_MUX0_DIV) = 0x00000001UL;
    osEE_mc_cgm_pll_init();
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}
#else
#error Unsupported SOC!
#endif
