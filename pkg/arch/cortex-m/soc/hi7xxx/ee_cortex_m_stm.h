/**
 * @file    ee_cortex_m_stm.h
 * @brief   hi7xxx STM system timer driver.
 */

#ifndef OSEE_CORTEX_M_STM_H
#define OSEE_CORTEX_M_STM_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_HI7XXX)

#include "ee_platform_types.h"

#define OSEE_HI7XXX_STM_DEV_NUM         1U

void osEE_cortex_m_stm_init(void);
uint32_t osEE_cortex_m_stm_get_cnt(void);
void osEE_cortex_m_stm_set_cmp(uint32_t value);
void osEE_cortex_m_stm_system_timer_init(void);
void osEE_cortex_m_stm_system_timer_handler(void);
uint32_t osEE_soc_swfrt_get_current_time(void);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_CORTEX_M_STM_H */
