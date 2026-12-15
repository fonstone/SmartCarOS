/**
 * @file    ee_cortex_m_mc_signal_soc_hal_internal.c
 * @brief   NXP S32K3xx MSCM IIRQ and MC_ME core-start implementation.
 */

#include "ee_internal.h"
#include "ee_s32k3xx_soc.h"
#include "ee_mcu_irq.h"
#include "ee_mscm_soc_internal.h"
#include "ee_mc_me_soc_internal.h"
#include "ee_cortex_m_mc_signal_soc_hal_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

OsEE_CDB *osEE_cortex_m_cdb_ptrs[OSEE_USED_CORES];
OsEE_CCB *osEE_cortex_m_ccb_ptrs[OSEE_USED_CORES];

OsEE_core_id osEE_cortex_m_core_id(void)
{
    return (OsEE_core_id)0U;
}

void osEE_cortex_m_mc_hal_init(void)
{
    uint8_t i;

    for (i = 0U; i < OSEE_USED_CORES; ++i) {
        osEE_cortex_m_cdb_ptrs[i] = NULL;
        osEE_cortex_m_ccb_ptrs[i] = NULL;
    }
    osEE_mscm_init();
}

void osEE_hal_signal_core(CoreIdType core_id)
{
    if (core_id < OSEE_USED_CORES) {
        OSEE_MSCM_IRCPN_IGRM(core_id, OSEE_MSCM_IIRQ_WAKE_INDEX) = 1UL;
        osEE_cortex_m_nvic_set_pending((OsEE_reg)OSEE_S32K3XX_INT1_IRQ);
    }
}

void osEE_hal_signal_broadcast(void)
{
    CoreIdType core;

    for (core = 0U; core < OSEE_USED_CORES; ++core) {
        OSEE_MSCM_IRCPN_IGRM(core, OSEE_MSCM_IIRQ_WAKE_INDEX) = 1UL;
    }
}

void osEE_hal_signal_core_shutdown_os(CoreIdType core_id)
{
    if (core_id < OSEE_USED_CORES) {
        OSEE_MSCM_IRCPN_IGRM(core_id, OSEE_MSCM_IIRQ_CONTROL_INDEX) = 1UL;
    }
}

void osEE_hal_signal_core_terminate_app(CoreIdType core_id)
{
    if (core_id < OSEE_USED_CORES) {
        OSEE_MSCM_IRCPN_IGRM(core_id, OSEE_MSCM_IIRQ_CONTROL_INDEX) = 1UL;
    }
}

void osEE_hal_signal_core_rpc(CoreIdType core_id)
{
    if (core_id < OSEE_USED_CORES) {
        OSEE_MSCM_IRCPN_IGRM(core_id, OSEE_MSCM_IIRQ_CONTROL_INDEX) = 1UL;
    }
}

OsEE_bool osEE_hal_start_core(CoreIdType core_id)
{
    if (core_id >= OSEE_USED_CORES) {
        return OSEE_FALSE;
    }
    osEE_mc_me_core_config(core_id, OSEE_S32K3XX_PRTN_0,
                           (uint32_t)&__isr_vector);
    osEE_mc_me_trigger_hw_core(core_id);
    return OSEE_TRUE;
}

OsEE_CDB *osEE_get_core_override(CoreIdType core_id)
{
    if (core_id >= OSEE_USED_CORES) {
        return NULL;
    }
    if (osEE_cortex_m_cdb_ptrs[core_id] != NULL) {
        return osEE_cortex_m_cdb_ptrs[core_id];
    }
    return &CDB;
}

OsEE_CDB *osEE_get_curr_core(void)
{
    return osEE_get_core_override(osEE_get_curr_core_id());
}
#else
#error Unsupported SOC!
#endif
