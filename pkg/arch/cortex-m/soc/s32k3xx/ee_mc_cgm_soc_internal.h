/**
 * @file    ee_mc_cgm_soc_internal.h
 * @brief   NXP S32K3xx MC_CGM clock generation module.
 */

#ifndef OSEE_MC_CGM_SOC_INTERNAL_H
#define OSEE_MC_CGM_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"
#include "ee_s32k3xx_soc.h"

#define OSEE_S32K3XX_MC_CGM_MUX0_CSC (OSEE_S32K3XX_MC_CGM_BASE + 0x00UL)
#define OSEE_S32K3XX_MC_CGM_MUX0_DIV (OSEE_S32K3XX_MC_CGM_BASE + 0x04UL)
#define OSEE_S32K3XX_MC_CGM_SC_SS   (OSEE_S32K3XX_MC_CGM_BASE + 0x08UL)

void osEE_mc_cgm_init(void);
void osEE_mc_cgm_pll_init(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_MC_CGM_SOC_INTERNAL_H */
