/**
 * @file    ee_cortex_m_wdog_soc_internal.c
 * @brief   NXP S32K1xx WDOG driver.
 */

#include "ee_internal.h"
#include "ee_s32k1xx_soc.h"
#include "ee_cortex_m_wdog_soc_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K1XX)

static void osEE_s32k1xx_wdog_unlock(void)
{
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CNT) =
        OSEE_S32K1XX_WDOG_UNLOCK_VALUE;
}

void osEE_s32k1xx_wdog_set_timeout(uint32_t timeout)
{
    osEE_s32k1xx_wdog_unlock();
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_TOVAL) = timeout;
}

void osEE_s32k1xx_wdog_feed(void)
{
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CNT) =
        OSEE_S32K1XX_WDOG_REFRESH1;
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CNT) =
        OSEE_S32K1XX_WDOG_REFRESH2;
}

void osEE_s32k1xx_wdog_disable(void)
{
    uint32_t cs;

    osEE_s32k1xx_wdog_unlock();
    cs = OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CS);
    cs &= ~0x00000020UL; /* clear WDOG_EN */
    cs |= 0x00000080UL;  /* allow update */
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CS) = cs;
    cs &= ~0x00000080UL;
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CS) = cs;
}

void osEE_s32k1xx_wdog_enable(void)
{
    uint32_t cs;

    osEE_s32k1xx_wdog_unlock();
    cs = OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CS);
    cs |= 0x00000020UL;  /* WDOG_EN */
    cs |= 0x00000080UL;  /* allow update */
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CS) = cs;
    cs &= ~0x00000080UL;
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CS) = cs;
}

void osEE_s32k1xx_wdog_init(void)
{
    uint32_t cs;

    osEE_s32k1xx_wdog_unlock();
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_WIN) = 0xFFFFUL;
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_TOVAL) = 0xFFFFUL;
    cs = OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CS);
#if (FEATURE_WDOG_CLK_FROM_LPO != 0)
    cs |= 0x00000040UL; /* LPO clock source */
#else
    cs &= ~0x00000040UL;
#endif
    cs |= 0x00000080UL;
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CS) = cs;
    cs &= ~0x00000080UL;
    OSEE_CORTEX_M_REG32(OSEE_S32K1XX_WDOG_CS) = cs;
    osEE_s32k1xx_wdog_feed();
}
#else
#error Unsupported SOC!
#endif
