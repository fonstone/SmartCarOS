/**
 * @file    ee_cortex_m_mc_signal_soc_hal_internal.h
 * @brief   NXP S32K3xx multicore signal HAL.
 */

#ifndef OSEE_CORTEX_M_MC_SIGNAL_SOC_HAL_INTERNAL_H
#define OSEE_CORTEX_M_MC_SIGNAL_SOC_HAL_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"

#ifndef OSEE_MSCM_IIRQ_WAKE_INDEX
#define OSEE_MSCM_IIRQ_WAKE_INDEX       0U
#endif
#ifndef OSEE_MSCM_IIRQ_CONTROL_INDEX
#define OSEE_MSCM_IIRQ_CONTROL_INDEX    1U
#endif

void osEE_cortex_m_mc_hal_init(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_CORTEX_M_MC_SIGNAL_SOC_HAL_INTERNAL_H */
