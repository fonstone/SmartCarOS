/**
 * @file    ee_stm_soc_internal.h
 * @brief   NXP S32K3xx STM System Timer module.
 */

#ifndef OSEE_STM_SOC_INTERNAL_H
#define OSEE_STM_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"

#define OSEE_STM_DEV_NUM            2U
#define OSEE_STM_DEV_STM0           0U
#define OSEE_STM_DEV_STM1           1U

extern CONST(OsEE_reg, OS_CONST) osEE_stm_base_address[OSEE_STM_DEV_NUM];

OsEE_reg osEE_cortex_m_st_get_base(uint8_t st_dev);
uint32_t osEE_cortex_m_st_get_cnt(uint8_t st_dev);
void osEE_cortex_m_st_set_cmp(uint8_t st_dev, uint32_t value);
void osEE_cortex_m_st_set_timeout(uint8_t st_dev, uint32_t value);
void osEE_cortex_m_st_init(void);
void osEE_cortex_m_st_system_timer_init(void);
void osEE_cortex_m_st_system_timer_handler(uint8_t st_dev, uint32_t timeout,
                                           uint32_t delta);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_STM_SOC_INTERNAL_H */
