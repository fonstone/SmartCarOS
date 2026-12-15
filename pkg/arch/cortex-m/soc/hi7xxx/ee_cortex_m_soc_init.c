/**
 * @file    ee_cortex_m_soc_init.c
 * @brief   HiSilicon hi7xxx SoC clock, power, watchdog and low-power init.
 */

#include "ee_internal.h"
#include "ee_hi7xxx_soc.h"
#include "ee_cortex_m_stm.h"
#include "ee_cortex_m_soc_override.h"

#if defined(OS_EE_ARCH_CORTEX_M_HI7XXX)

void osEE_hi7xxx_clock_init(void)
{
    /* CRG/PLL/SYSCLK setup; use FIRC/PLL defaults provided by the SoC. */
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_PLL_CTRL) = 0x00000001UL;
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_SYSCLK_CTRL) = 0x00000001UL;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

void osEE_hi7xxx_power_init(void)
{
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_CRG_CLK_EN) |= 0x00000001UL;
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_CRG_RST_CTRL) &= ~0x00000001UL;
}

void osEE_hi7xxx_wdt_init(void)
{
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_WDT_BASE) = 0x00000000UL;
}

void osEE_hi7xxx_sleep_enter(void)
{
    /* Coordinate low-power entry through CRG/SCU. */
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_SCU_SYS_CTRL) |= 0x00000002UL;
    __asm__ volatile ("dsb\n\tdsb\n\twfi" ::: "memory");
}

void osEE_hi7xxx_wakeup(void)
{
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_SCU_SYS_CTRL) &= ~0x00000002UL;
}

void osEE_cortex_m_soc_init(void)
{
    uint32_t clk = OSEE_CORTEX_M_REG32(OSEE_HI7XXX_PLL_CTRL);

    (void)clk;
    osEE_hi7xxx_clock_init();
    osEE_hi7xxx_power_init();
    osEE_hi7xxx_wdt_init();
#if (defined(OSTICKDURATION)) || (defined(OSEE_HAS_SYSTEM_TIMER))
    osEE_cortex_m_stm_system_timer_init();
#endif
    osEE_cortex_m_set_vtor((uintptr_t)&__isr_vector);
}
#else
#error Unsupported SOC!
#endif
