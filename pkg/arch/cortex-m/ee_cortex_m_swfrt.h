/**
 * @file    ee_cortex_m_swfrt.h
 * @brief   Cortex-M software free-running timer (SWFRT).
 */

#ifndef OSEE_CORTEX_M_SWFRT_H
#define OSEE_CORTEX_M_SWFRT_H

#include "ee_platform_types.h"

typedef uint32_t OsEE_cortex_m_swfrt_time_t;

void osEE_cortex_m_swfrt_init(void);
uint32_t osEE_cortex_m_swfrt_get_current_time(void);
uint32_t osEE_soc_swfrt_get_current_time(void);

#endif /* OSEE_CORTEX_M_SWFRT_H */
