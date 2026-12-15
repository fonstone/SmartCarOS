/**
 * @file    ee_cortex_m_wdog_soc_internal.h
 * @brief   NXP S32K1xx WDOG register helpers.
 */

#ifndef OSEE_CORTEX_M_WDOG_SOC_INTERNAL_H
#define OSEE_CORTEX_M_WDOG_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K1XX)

#include "ee_platform_types.h"
#include "ee_hal.h"

#define OSEE_S32K1XX_WDOG_BASE          0x40052000UL
#define OSEE_S32K1XX_WDOG_CS            (OSEE_S32K1XX_WDOG_BASE + 0x00UL)
#define OSEE_S32K1XX_WDOG_CNT           (OSEE_S32K1XX_WDOG_BASE + 0x04UL)
#define OSEE_S32K1XX_WDOG_TOVAL         (OSEE_S32K1XX_WDOG_BASE + 0x08UL)
#define OSEE_S32K1XX_WDOG_WIN           (OSEE_S32K1XX_WDOG_BASE + 0x0CUL)
#define OSEE_S32K1XX_WDOG_UNLOCK_VALUE  0xD928C520UL
#define OSEE_S32K1XX_WDOG_REFRESH1      0xA602UL
#define OSEE_S32K1XX_WDOG_REFRESH2      0xB480UL

/* Optional LPO clock source selection. */
#ifndef FEATURE_WDOG_CLK_FROM_LPO
#define FEATURE_WDOG_CLK_FROM_LPO       0
#endif

void osEE_s32k1xx_wdog_init(void);
void osEE_s32k1xx_wdog_enable(void);
void osEE_s32k1xx_wdog_disable(void);
void osEE_s32k1xx_wdog_set_timeout(uint32_t timeout);
void osEE_s32k1xx_wdog_feed(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_CORTEX_M_WDOG_SOC_INTERNAL_H */
