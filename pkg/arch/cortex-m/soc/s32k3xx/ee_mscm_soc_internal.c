/**
 * @file    ee_mscm_soc_internal.c
 * @brief   NXP S32K3xx MSCM signal and acknowledge implementation.
 */

#include "ee_internal.h"
#include "ee_mscm_soc_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

void osEE_mscm_init(void)
{
    uint8_t core;
    uint8_t idx;

    for (core = 0U; core < OSEE_USED_CORES; ++core) {
        for (idx = 0U; idx < 2U; ++idx) {
            OSEE_MSCM_IRCPN_IGRM(core, idx) = 0UL;
            OSEE_MSCM_IRCPN_ISRM(core, idx) = 0UL;
        }
    }
}

void osEE_mscm_signal_core(CoreIdType core, uint8_t index)
{
    if ((core < OSEE_USED_CORES) && (index < 2U)) {
        OSEE_MSCM_IRCPN_IGRM(core, index) = 1UL;
    }
}

void osEE_mscm_clear_core_irq(CoreIdType core, uint8_t index)
{
    if ((core < OSEE_USED_CORES) && (index < 2U)) {
        OSEE_MSCM_IRCPN_ISRM(core, index) =
            OSEE_MSCM_IRCPN_ISRM_CLEAN_MASK;
    }
}
#else
#error Unsupported SOC!
#endif
