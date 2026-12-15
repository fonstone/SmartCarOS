/**
 * @file    ee_ftm_soc_internal.h
 * @brief   NXP S32K1xx FTM timer tables and driver.
 */

#ifndef OSEE_FTM_SOC_INTERNAL_H
#define OSEE_FTM_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K1XX)

#include "ee_platform_types.h"
#include "ee_s32k1xx_soc.h"

extern CONST(OsEE_reg, OS_CONST)
    osEE_ftm_base_address[OSEE_S32K1XX_FTM_DEV_NUM];
extern CONST(OsEE_reg, OS_CONST)
    osEE_ftm_pcc_clock_base[OSEE_S32K1XX_FTM_DEV_NUM];

void osEE_s32k1xx_ftm_init(void);
OsEE_reg osEE_s32k1xx_ftm_get_base(uint8_t dev);
void osEE_s32k1xx_ftm_clock_enable(uint8_t dev);
void osEE_s32k1xx_ftm_set_period(uint8_t dev, uint32_t period);
void osEE_s32k1xx_ftm_enable_irq(uint8_t dev, OsEE_isr_src_id irq);
void osEE_s32k1xx_ftm_system_timer_init(void);
void osEE_s32k1xx_ftm_system_timer_handler(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_FTM_SOC_INTERNAL_H */
