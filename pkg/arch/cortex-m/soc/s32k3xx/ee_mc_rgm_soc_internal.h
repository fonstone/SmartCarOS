/**
 * @file    ee_mc_rgm_soc_internal.h
 * @brief   NXP S32K3xx MC_RGM reset generation module.
 */

#ifndef OSEE_MC_RGM_SOC_INTERNAL_H
#define OSEE_MC_RGM_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"
#include "ee_s32k3xx_soc.h"

#define OSEE_S32K3XX_MC_RGM_DES    (OSEE_S32K3XX_MC_RGM_BASE + 0x00UL)
#define OSEE_S32K3XX_MC_RGM_FERD   (OSEE_S32K3XX_MC_RGM_BASE + 0x08UL)
#define OSEE_S32K3XX_MC_RGM_FBRE   (OSEE_S32K3XX_MC_RGM_BASE + 0x0CUL)
#define OSEE_S32K3XX_MC_RGM_FES    (OSEE_S32K3XX_MC_RGM_BASE + 0x18UL)

void osEE_mc_rgm_init(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_MC_RGM_SOC_INTERNAL_H */
