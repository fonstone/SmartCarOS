/**
 * @file    ee_cortex_m_stm.c
 * @brief   hi7xxx STM implementation (32-bit tick domain).
 */

#include "ee_internal.h"
#include "ee_hi7xxx_soc.h"
#include "ee_mcu_irq.h"
#include "ee_cortex_m_stm.h"

#if defined(OS_EE_ARCH_CORTEX_M_HI7XXX)

void osEE_cortex_m_stm_init(void)
{
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_STM_CR) = 1UL;
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_STM_CNT) = 0UL;
}

uint32_t osEE_cortex_m_stm_get_cnt(void)
{
    return OSEE_CORTEX_M_REG32(OSEE_HI7XXX_STM_CNT);
}

void osEE_cortex_m_stm_set_cmp(uint32_t value)
{
    OSEE_CORTEX_M_REG32(OSEE_HI7XXX_STM_CMP) = value;
}

uint32_t osEE_soc_swfrt_get_current_time(void)
{
    return osEE_cortex_m_stm_get_cnt();
}

void osEE_cortex_m_stm_system_timer_init(void)
{
    uint32_t period;

    osEE_cortex_m_stm_init();
#if (defined(OSTICKDURATION))
    period = (uint32_t)OSEE_NANO_TO_TICKS((uint64_t)OSTICKDURATION,
                                           (uint64_t)SYSTEM_CLOCK_FRQ);
#else
    period = (uint32_t)(SYSTEM_CLOCK_FRQ / 1000UL);
#endif
    if (period == 0U) {
        period = 1U;
    }
    osEE_cortex_m_stm_set_cmp(osEE_cortex_m_stm_get_cnt() + period);
    osEE_cortex_m_configure_isr(OSEE_HI7XXX_STM_IRQ, 0x40U, OSEE_TRUE);
}

void osEE_cortex_m_stm_system_timer_handler(void)
{
    OsEE_reg const flags = osEE_hal_begin_nested_primitive();
#if (defined(OSEE_HAS_COUNTERS))
    OsEE_CDB *p_cdb = osEE_get_curr_core();

    if ((p_cdb != NULL) && (p_cdb->p_sys_counter_db != NULL)) {
        osEE_counter_increment(p_cdb->p_sys_counter_db);
    }
#endif
    osEE_hal_end_nested_primitive(flags);
}
#else
#error Unsupported SOC!
#endif
