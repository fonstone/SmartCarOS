/**
 * @file    ee_mc_me_soc_internal.c
 * @brief   NXP S32K3xx MC_ME core startup and reset control.
 */

#include "ee_internal.h"
#include "ee_mc_me_soc_internal.h"
#include "ee_mc_cgm_soc_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

static uintptr_t osEE_mc_me_core_base(CoreIdType core)
{
    switch (core) {
    case 0U:
        return (uintptr_t)OSEE_S32K3XX_MC_ME_PRTN0_CORE0_CTRL;
    case 1U:
        return (uintptr_t)OSEE_S32K3XX_MC_ME_PRTN0_CORE1_CTRL;
    case 2U:
        return (uintptr_t)OSEE_S32K3XX_MC_ME_PRTN0_CORE2_CTRL;
    default:
        return 0U;
    }
}

void osEE_mc_me_core_config(CoreIdType core, uint8_t prtn,
                            uint32_t isr_vector_addr)
{
    uintptr_t const base = osEE_mc_me_core_base(core);

    (void)prtn;
    if (base != 0U) {
        OSEE_CORTEX_M_REG32(base + 0x20UL) = isr_vector_addr;
        OSEE_CORTEX_M_REG32(base + 0x00UL) =
            (OSEE_S32K3XX_MC_ME_CTRL_KEY << 16U) |
            OSEE_S32K3XX_MC_ME_CORE_ENABLE;
    }
}

void osEE_mc_me_trigger_hw_core(CoreIdType core)
{
    uintptr_t const base = osEE_mc_me_core_base(core);

    if (base != 0U) {
        OSEE_CORTEX_M_REG32(base + 0x04UL) = 1UL;
    }
}

void osEE_mc_me_core_halt(CoreIdType core)
{
    uintptr_t const base = osEE_mc_me_core_base(core);

    if (base != 0U) {
        OSEE_CORTEX_M_REG32(base + 0x00UL) =
            (OSEE_S32K3XX_MC_ME_CTRL_KEY << 16U) |
            OSEE_S32K3XX_MC_ME_CORE_HALT;
    }
}

void osEE_mc_me_init(void)
{
    uint32_t const prtn = OSEE_S32K3XX_PRTN_0;

    (void)prtn;
    osEE_mc_me_core_config(0U, 0U, (uint32_t)&__isr_vector);
}
#else
#error Unsupported SOC!
#endif
