/**
 * @file    ee_cortex_m_mc_soc_internal.c
 * @brief   NXP S32K3xx multicore interrupt initialization and dispatch.
 */

#include "ee_internal.h"
#include "ee_s32k3xx_soc.h"
#include "ee_mcu_irq.h"
#include "ee_mscm_soc_internal.h"
#include "ee_sema42_soc_internal.h"
#include "ee_cortex_m_mc_soc_internal.h"
#include "ee_cortex_m_mc_signal_soc_hal_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

void osEE_cortex_m_inter_irqs_init(void)
{
    osEE_cortex_m_configure_isr(OSEE_S32K3XX_INT0_SRC_ID,
                                (OsEE_isr_prio)OSEE_S32K3XX_INT0_PRIO,
                                OSEE_TRUE);
    osEE_cortex_m_configure_isr(OSEE_S32K3XX_INT1_SRC_ID,
                                (OsEE_isr_prio)OSEE_S32K3XX_INT1_PRIO,
                                OSEE_TRUE);
}

void osEE_cortex_m_mc_irq_handler(OsEE_isr_src_id source_id)
{
    osEE_curr_task_time_pause();
    osEE_do_action_async();
    osEE_cortex_m_early_preemption_check();
    if (source_id == OSEE_S32K3XX_INT0_SRC_ID) {
        osEE_mscm_clear_core_irq(osEE_get_curr_core_id(),
                                 OSEE_MSCM_IIRQ_WAKE_INDEX);
    } else {
        osEE_mscm_clear_core_irq(osEE_get_curr_core_id(),
                                 OSEE_MSCM_IIRQ_CONTROL_INDEX);
    }
    if (source_id == OSEE_S32K3XX_INT0_SRC_ID) {
        osEE_cortex_m_nvic_clear_pending((OsEE_reg)OSEE_S32K3XX_INT0_IRQ);
    } else {
        osEE_cortex_m_nvic_clear_pending((OsEE_reg)OSEE_S32K3XX_INT1_IRQ);
    }
    osEE_cortex_m_trigger_pend_sv();
}

void osEE_cortex_m_mc_soc_init(void)
{
    osEE_cortex_m_mc_hal_init();
    osEE_cortex_m_inter_irqs_init();
#if (defined(OSEE_HAS_TIMING_PROTECTION)) || (defined(OSEE_HAS_SYSTEM_TIMER))
    osEE_sema42_init();
#endif
}
#else
#error Unsupported SOC!
#endif
