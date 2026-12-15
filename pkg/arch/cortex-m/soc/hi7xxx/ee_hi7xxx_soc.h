/**
 * @file    ee_hi7xxx_soc.h
 * @brief   HiSilicon hi7xxx SoC register bases.
 */

#ifndef OSEE_HI7XXX_SOC_H
#define OSEE_HI7XXX_SOC_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_HI7XXX)

#include "ee_platform_types.h"
#include "ee_hal.h"
#include "ee_cortex_m_soc_override.h"

#define OSEE_HI7XXX_CRG_BASE            0x40010000UL
#define OSEE_HI7XXX_SCU_BASE            0x40020000UL
#define OSEE_HI7XXX_SYSCLK_BASE         0x40030000UL
#define OSEE_HI7XXX_PLL_BASE            0x40031000UL
#define OSEE_HI7XXX_STM_BASE            0x40040000UL
#define OSEE_HI7XXX_WDT_BASE            0x40050000UL

#define OSEE_HI7XXX_CRG_CLK_EN          (OSEE_HI7XXX_CRG_BASE + 0x00UL)
#define OSEE_HI7XXX_CRG_RST_CTRL        (OSEE_HI7XXX_CRG_BASE + 0x04UL)
#define OSEE_HI7XXX_SCU_SYS_CTRL        (OSEE_HI7XXX_SCU_BASE + 0x00UL)
#define OSEE_HI7XXX_SYSCLK_CTRL         (OSEE_HI7XXX_SYSCLK_BASE + 0x00UL)
#define OSEE_HI7XXX_PLL_CTRL            (OSEE_HI7XXX_PLL_BASE + 0x00UL)
#define OSEE_HI7XXX_STM_CR              (OSEE_HI7XXX_STM_BASE + 0x00UL)
#define OSEE_HI7XXX_STM_CNT             (OSEE_HI7XXX_STM_BASE + 0x04UL)
#define OSEE_HI7XXX_STM_CMP             (OSEE_HI7XXX_STM_BASE + 0x08UL)

void osEE_hi7xxx_clock_init(void);
void osEE_hi7xxx_power_init(void);
void osEE_hi7xxx_wdt_init(void);
void osEE_hi7xxx_sleep_enter(void);
void osEE_hi7xxx_wakeup(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_HI7XXX_SOC_H */
