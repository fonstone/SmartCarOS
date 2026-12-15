/**
 * @file    ee_cortex_m_swfrt.c
 * @brief   Cortex-M SWFRT and timing-protection tick hooks.
 */

#include "ee_internal.h"
#include "ee_cortex_m_swfrt.h"
#include "ee_cortex_m_tp_hal_internal.h"

#define OSEE_CORTEX_M_DWT_BASE      0xE0001000UL
#define OSEE_CORTEX_M_DWT_CTRL      (OSEE_CORTEX_M_DWT_BASE + 0x00UL)
#define OSEE_CORTEX_M_DWT_CYCCNT    (OSEE_CORTEX_M_DWT_BASE + 0x04UL)

#if defined(__GNUC__)
#define OSEE_SWFRT_WEAK __attribute__((weak))
#else
#define OSEE_SWFRT_WEAK
#endif

static uint32_t osEE_cortex_m_swfrt_software_count;

OSEE_SWFRT_WEAK uint32_t osEE_cortex_m_swfrt_get_hw_count(void)
{
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__) || \
    defined(__ARM_ARCH_8M_MAIN__) || defined(__ARM_ARCH_8M_BASE__)
    return OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_DWT_CYCCNT);
#else
    return ++osEE_cortex_m_swfrt_software_count;
#endif
}

void osEE_cortex_m_swfrt_init(void)
{
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__)
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_DWT_CTRL) |= 1UL;
#endif
    osEE_cortex_m_swfrt_software_count = 0U;
}

OSEE_SWFRT_WEAK uint32_t osEE_soc_swfrt_get_current_time(void)
{
    return osEE_cortex_m_swfrt_get_hw_count();
}

uint32_t osEE_cortex_m_swfrt_get_current_time(void)
{
    return osEE_soc_swfrt_get_current_time();
}

#if defined(OSEE_HAS_TIMING_PROTECTION)
uint32_t osEE_tp_hal_get_tick(void)
{
    return osEE_cortex_m_swfrt_get_current_time();
}
#endif /* OSEE_HAS_TIMING_PROTECTION */

#if defined(OSEE_HAS_ARTI)
uint32_t osEE_trace_hal_get_tick(void)
{
    return osEE_cortex_m_swfrt_get_current_time();
}
#endif /* OSEE_HAS_ARTI */
