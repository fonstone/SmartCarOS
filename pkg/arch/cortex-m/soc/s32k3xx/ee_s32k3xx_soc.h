/**
 * @file    ee_s32k3xx_soc.h
 * @brief   NXP S32K3xx SoC register bases.
 */

#ifndef OSEE_S32K3XX_SOC_H
#define OSEE_S32K3XX_SOC_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"
#include "ee_hal.h"
#include "ee_cortex_m_soc_override.h"

#define OSEE_S32K3XX_MC_ME_BASE         0x402DC000UL
#define OSEE_S32K3XX_MC_CGM_BASE        0x402D8000UL
#define OSEE_S32K3XX_MC_RGM_BASE        0x402D9000UL
#define OSEE_S32K3XX_MSCM_BASE          0x40260000UL
#define OSEE_S32K3XX_SEMA42_BASE        0x40460000UL

#define OSEE_S32K3XX_STM0_BASE          0x40274000UL
#define OSEE_S32K3XX_STM1_BASE          0x40474000UL
#define OSEE_S32K3XX_STM_DEV_NUM        2U

#define OSEE_S32K3XX_STM_CR_OFFSET      0x00UL
#define OSEE_S32K3XX_STM_CNT_OFFSET     0x04UL
#define OSEE_S32K3XX_STM_CCR0_OFFSET    0x10UL
#define OSEE_S32K3XX_STM_CIR0_OFFSET    0x14UL

#define OSEE_S32K3XX_PCC_BASE           0x402E0000UL
#define OSEE_S32K3XX_PCC_STM0_CLK       (OSEE_S32K3XX_PCC_BASE + 0x100UL)
#define OSEE_S32K3XX_PCC_STM1_CLK       (OSEE_S32K3XX_PCC_BASE + 0x104UL)

#define OSEE_S32K3XX_MC_ME_PRTN0_CORE0_CTRL  (OSEE_S32K3XX_MC_ME_BASE + 0x200UL)
#define OSEE_S32K3XX_MC_ME_PRTN0_CORE1_CTRL  (OSEE_S32K3XX_MC_ME_BASE + 0x240UL)
#define OSEE_S32K3XX_MC_ME_PRTN0_CORE2_CTRL  (OSEE_S32K3XX_MC_ME_BASE + 0x280UL)
#define OSEE_S32K3XX_MC_ME_CTRL_KEY         0x5AF0UL
#define OSEE_S32K3XX_MC_ME_CORE_ENABLE      0x01UL
#define OSEE_S32K3XX_MC_ME_CORE_HALT        0x02UL

#define OSEE_S32K3XX_PRTN_0                0U

void osEE_mc_me_init(void);
void osEE_mc_cgm_init(void);
void osEE_mc_rgm_init(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_S32K3XX_SOC_H */
