/**
 * @file    ee_mc_me_soc_internal.h
 * @brief   NXP S32K3xx MC_ME mode/core control.
 */

#ifndef OSEE_MC_ME_SOC_INTERNAL_H
#define OSEE_MC_ME_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"
#include "ee_s32k3xx_soc.h"

void osEE_mc_me_core_config(CoreIdType core, uint8_t prtn,
                            uint32_t isr_vector_addr);
void osEE_mc_me_trigger_hw_core(CoreIdType core);
void osEE_mc_me_core_halt(CoreIdType core);
void osEE_mc_me_init(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_MC_ME_SOC_INTERNAL_H */
