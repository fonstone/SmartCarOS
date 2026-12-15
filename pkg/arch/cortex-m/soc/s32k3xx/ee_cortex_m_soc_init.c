/**
 * @file    ee_cortex_m_soc_init.c
 * @brief   NXP S32K3xx SoC platform initialization.
 */

#include "ee_internal.h"
#include "ee_s32k3xx_soc.h"
#include "ee_mc_me_soc_internal.h"
#include "ee_mc_cgm_soc_internal.h"
#include "ee_mc_rgm_soc_internal.h"
#include "ee_cortex_m_mc_soc_internal.h"
#include "ee_stm_soc_internal.h"
#include "ee_cortex_m_soc_override.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

void osEE_cortex_m_soc_init(void)
{
    osEE_mc_rgm_init();
    osEE_mc_cgm_init();
    osEE_mc_me_init();
    osEE_cortex_m_mc_soc_init();
#if (defined(OSTICKDURATION)) || (defined(OSEE_HAS_SYSTEM_TIMER))
    osEE_cortex_m_st_system_timer_init();
#endif
    osEE_cortex_m_set_vtor((uintptr_t)&__isr_vector);
}
#else
#error Unsupported SOC!
#endif
