/**
 * @file    ee_stm_soc_internal.c
 * @brief   NXP S32K3xx STM driver with lost-tick recovery.
 */

#include "ee_internal.h"
#include "ee_s32k3xx_soc.h"
#include "ee_mcu_irq.h"
#include "ee_stm_soc_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#define OS_START_SEC_CONST
#include "Os_MemMap.h"
CONST(OsEE_reg, OS_CONST) osEE_stm_base_address[OSEE_S32K3XX_STM_DEV_NUM] = {
    OSEE_S32K3XX_STM0_BASE,
    OSEE_S32K3XX_STM1_BASE
};
#define OS_STOP_SEC_CONST
#include "Os_MemMap.h"

OsEE_reg osEE_cortex_m_st_get_base(uint8_t st_dev)
{
    if (st_dev >= OSEE_S32K3XX_STM_DEV_NUM) {
        return 0UL;
    }
    return osEE_stm_base_address[st_dev];
}

uint32_t osEE_cortex_m_st_get_cnt(uint8_t st_dev)
{
    OsEE_reg const base = osEE_cortex_m_st_get_base(st_dev);

    if (base == 0UL) {
        return 0U;
    }
    return OSEE_CORTEX_M_REG32(base + OSEE_S32K3XX_STM_CNT_OFFSET);
}

void osEE_cortex_m_st_set_cmp(uint8_t st_dev, uint32_t value)
{
    OsEE_reg const base = osEE_cortex_m_st_get_base(st_dev);

    if (base != 0UL) {
        OSEE_CORTEX_M_REG32(base + OSEE_S32K3XX_STM_CCR0_OFFSET) = value;
    }
}

void osEE_cortex_m_st_set_timeout(uint8_t st_dev, uint32_t value)
{
    osEE_cortex_m_st_set_cmp(st_dev, value);
}

void osEE_cortex_m_st_init(void)
{
    uint8_t i;

    for (i = 0U; i < OSEE_S32K3XX_STM_DEV_NUM; ++i) {
        OsEE_reg const base = osEE_cortex_m_st_get_base(i);
        if (base != 0UL) {
            OSEE_CORTEX_M_REG32(base + OSEE_S32K3XX_STM_CR_OFFSET) = 1UL;
            OSEE_CORTEX_M_REG32(base + OSEE_S32K3XX_STM_CNT_OFFSET) = 0UL;
            OSEE_CORTEX_M_REG32(base + OSEE_S32K3XX_STM_CIR0_OFFSET) = 1UL;
        }
    }
}

void osEE_cortex_m_st_system_timer_init(void)
{
    uint32_t period;

    osEE_cortex_m_st_init();
#if (defined(OSTICKDURATION))
    period = (uint32_t)OSEE_NANO_TO_TICKS((uint64_t)OSTICKDURATION,
                                           (uint64_t)SYSTEM_CLOCK_FRQ);
#else
    period = (uint32_t)(SYSTEM_CLOCK_FRQ / 1000UL);
#endif
    if (period == 0U) {
        period = 1U;
    }
    osEE_cortex_m_st_set_cmp(0U, osEE_cortex_m_st_get_cnt(0U) + period);
    osEE_cortex_m_configure_isr(OSEE_S32K3XX_STM0_IRQ, 0x40U, OSEE_TRUE);
}

typedef int32_t StmDeltaType;

void osEE_cortex_m_st_system_timer_handler(uint8_t st_dev, uint32_t timeout,
                                           uint32_t delta)
{
    OsEE_reg flags = osEE_hal_begin_nested_primitive();
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    uint32_t curr;
    uint32_t lost_ticks = 0U;

    do {
        OSEE_CORTEX_M_REG32(osEE_cortex_m_st_get_base(st_dev) +
                            OSEE_S32K3XX_STM_CIR0_OFFSET) = 1UL;
        if ((p_cdb != NULL) && (p_cdb->p_sys_counter_db != NULL)) {
            osEE_counter_increment(p_cdb->p_sys_counter_db);
        }
        curr = osEE_cortex_m_st_get_cnt(st_dev);
        while (((StmDeltaType)(curr - timeout)) > (StmDeltaType)delta) {
            if ((p_cdb != NULL) && (p_cdb->p_sys_counter_db != NULL)) {
                osEE_counter_increment(p_cdb->p_sys_counter_db);
            }
            ++lost_ticks;
            timeout += delta;
        }
        osEE_cortex_m_st_set_timeout(st_dev, timeout);
    } while (((StmDeltaType)(curr - timeout)) >= 0);
    (void)lost_ticks;
    osEE_hal_end_nested_primitive(flags);
}

#if (defined(OSEE_HAS_TIMING_PROTECTION)) || (defined(OSEE_HAS_SYSTEM_TIMER))
uint32_t osEE_soc_swfrt_get_current_time(void)
{
    return osEE_cortex_m_st_get_cnt(0U);
}
#endif
#else
#error Unsupported SOC!
#endif
