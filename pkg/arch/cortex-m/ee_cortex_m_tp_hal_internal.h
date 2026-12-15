/**
 * @file    ee_cortex_m_tp_hal_internal.h
 * @brief   Cortex-M timing-protection HAL hooks.
 */

#ifndef OSEE_CORTEX_M_TP_HAL_INTERNAL_H
#define OSEE_CORTEX_M_TP_HAL_INTERNAL_H

#include "ee_platform_types.h"

void osEE_curr_task_time_pause(void);
void osEE_curr_task_time_resume(void);
void osEE_do_action_async(void);
void osEE_cortex_m_early_preemption_check(void);

uint32_t osEE_cortex_m_swfrt_get_current_time(void);

#define OSEE_TP_HAL_GET_TICK() osEE_cortex_m_swfrt_get_current_time()

#endif /* OSEE_CORTEX_M_TP_HAL_INTERNAL_H */
