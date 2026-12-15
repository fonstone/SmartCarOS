/**
 * @file    ee_mscm_soc_internal.h
 * @brief   NXP S32K3xx MSCM inter-core interrupt router.
 */

#ifndef OSEE_MSCM_SOC_INTERNAL_H
#define OSEE_MSCM_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"
#include "ee_s32k3xx_soc.h"

#define OSEE_MSCM_IRCPN_IGRM_ADDR(core, idx) \
    (OSEE_S32K3XX_MSCM_BASE + 0x0040UL + \
     ((uint32_t)(core) * 0x10UL) + ((uint32_t)(idx) * 4UL))
#define OSEE_MSCM_IRCPN_IGRM(core, idx) \
    (OSEE_CORTEX_M_REG32(OSEE_MSCM_IRCPN_IGRM_ADDR((core), (idx))))
#define OSEE_MSCM_IRCPN_ISRM_ADDR(core, idx) \
    (OSEE_S32K3XX_MSCM_BASE + 0x0080UL + \
     ((uint32_t)(core) * 0x10UL) + ((uint32_t)(idx) * 4UL))
#define OSEE_MSCM_IRCPN_ISRM(core, idx) \
    (OSEE_CORTEX_M_REG32(OSEE_MSCM_IRCPN_ISRM_ADDR((core), (idx))))
#define OSEE_MSCM_IRCPN_ISRM_CLEAN_MASK     0x3U

void osEE_mscm_init(void);
void osEE_mscm_signal_core(CoreIdType core, uint8_t index);
void osEE_mscm_clear_core_irq(CoreIdType core, uint8_t index);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_MSCM_SOC_INTERNAL_H */
