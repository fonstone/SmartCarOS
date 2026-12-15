/**
 * @file    ee_mc_rgm_soc_internal.c
 * @brief   NXP S32K3xx MC_RGM reset generation configuration.
 */

#include "ee_internal.h"
#include "ee_mc_rgm_soc_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

void osEE_mc_rgm_init(void)
{
    /* Clear functional reset status and enable destructive/functional reset
     * escalation minimum set. */
    OSEE_CORTEX_M_REG32(OSEE_S32K3XX_MC_RGM_FES) = 0xFFFFFFFFUL;
    OSEE_CORTEX_M_REG32(OSEE_S32K3XX_MC_RGM_FERD) = 0xFFFFFFFFUL;
    OSEE_CORTEX_M_REG32(OSEE_S32K3XX_MC_RGM_FBRE) = 0x00000000UL;
    OSEE_CORTEX_M_REG32(OSEE_S32K3XX_MC_RGM_DES) |= 0x00000010UL;
}
#else
#error Unsupported SOC!
#endif
