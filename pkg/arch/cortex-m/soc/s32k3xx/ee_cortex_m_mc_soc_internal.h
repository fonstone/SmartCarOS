/**
 * @file    ee_cortex_m_mc_soc_internal.h
 * @brief   NXP S32K3xx multicore interrupt and action dispatch.
 */

#ifndef OSEE_CORTEX_M_MC_SOC_INTERNAL_H
#define OSEE_CORTEX_M_MC_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"

void osEE_cortex_m_inter_irqs_init(void);
void osEE_cortex_m_mc_irq_handler(OsEE_isr_src_id source_id);
void osEE_cortex_m_mc_soc_init(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_CORTEX_M_MC_SOC_INTERNAL_H */
