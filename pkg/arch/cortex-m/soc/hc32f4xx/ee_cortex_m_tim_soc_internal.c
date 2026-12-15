/**
 * @file    ee_cortex_m_tim_soc_internal.c
 * @brief   HC32F4xx TIM6U1-U4 system timer implementation.
 */

#include "ee_internal.h"
#include "ee_hc32f4xx_soc.h"
#include "ee_mcu_irq.h"
#include "ee_cortex_m_tim_soc_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_HC32F4XX)

#define OS_START_SEC_CONST
#include "Os_MemMap.h"
CONST(OsEE_reg, OS_CONST)
    osEE_tim6u_base_address[OSEE_HC32F4XX_TIM6U_DEV_NUM] = {
    OSEE_HC32F4XX_TIM6U1_BASE,
    OSEE_HC32F4XX_TIM6U2_BASE,
    OSEE_HC32F4XX_TIM6U3_BASE,
    OSEE_HC32F4XX_TIM6U4_BASE
};
CONST(OsEE_reg, OS_CONST)
    osEE_tim6u_pwc_fcg2_mask[OSEE_HC32F4XX_TIM6U_DEV_NUM] = {
    OSEE_HC32F4XX_PWC_FCG2_TIM6U(0U),
    OSEE_HC32F4XX_PWC_FCG2_TIM6U(1U),
    OSEE_HC32F4XX_PWC_FCG2_TIM6U(2U),
    OSEE_HC32F4XX_PWC_FCG2_TIM6U(3U)
};
CONST(uint32_t, OS_CONST)
    osEE_tim6u_max_period[OSEE_HC32F4XX_TIM6U_DEV_NUM] = {
    OSEE_HC32F4XX_TIM6U_MAX_PERIOD,
    OSEE_HC32F4XX_TIM6U_MAX_PERIOD,
    OSEE_HC32F4XX_TIM6U_MAX_PERIOD,
    OSEE_HC32F4XX_TIM6U_MAX_PERIOD
};
#define OS_STOP_SEC_CONST
#include "Os_MemMap.h"

OsEE_reg osEE_hc32f4xx_tim_get_base(uint8_t dev)
{
    if (dev >= OSEE_HC32F4XX_TIM6U_DEV_NUM) {
        return 0UL;
    }
    return osEE_tim6u_base_address[dev];
}

void osEE_hc32f4xx_tim_clock_enable(uint8_t dev)
{
    if (dev < OSEE_HC32F4XX_TIM6U_DEV_NUM) {
        OSEE_CORTEX_M_REG32(OSEE_HC32F4XX_PWC_FCG2) |=
            (uint32_t)osEE_tim6u_pwc_fcg2_mask[dev];
    }
}

void osEE_hc32f4xx_tim_set_period(uint8_t dev, uint32_t period)
{
    OsEE_reg const base = osEE_hc32f4xx_tim_get_base(dev);
    uint32_t max_period;

    if (base == 0UL) {
        return;
    }
    max_period = osEE_tim6u_max_period[dev];
    if (period == 0U) {
        period = 1U;
    }
    if (period > max_period) {
        period = max_period;
    }
    OSEE_CORTEX_M_REG32(base + OSEE_HC32F4XX_TIM_ARR_OFFSET) = period - 1U;
    OSEE_CORTEX_M_REG32(base + OSEE_HC32F4XX_TIM_CNT_OFFSET) = 0UL;
    OSEE_CORTEX_M_REG32(base + OSEE_HC32F4XX_TIM_CR_OFFSET) = 1UL;
}

void osEE_hc32f4xx_tim_init(void)
{
    uint8_t i;

    OSEE_CORTEX_M_REG32(OSEE_HC32F4XX_PWC_FCG2) |=
        osEE_tim6u_pwc_fcg2_mask[0U] |
        osEE_tim6u_pwc_fcg2_mask[1U] |
        osEE_tim6u_pwc_fcg2_mask[2U] |
        osEE_tim6u_pwc_fcg2_mask[3U];
    for (i = 0U; i < OSEE_HC32F4XX_TIM6U_DEV_NUM; ++i) {
        osEE_hc32f4xx_tim_clock_enable(i);
    }
}

void osEE_hc32f4xx_tim_system_timer_init(void)
{
    uint32_t period;

    osEE_hc32f4xx_tim_init();
#if (defined(OSTICKDURATION))
    period = (uint32_t)OSEE_NANO_TO_TICKS((uint64_t)OSTICKDURATION,
                                           (uint64_t)SYSTEM_CLOCK_FRQ);
#else
    period = (uint32_t)(SYSTEM_CLOCK_FRQ / 1000UL);
#endif
    osEE_hc32f4xx_tim_set_period(0U, period);
    osEE_cortex_m_configure_isr(OSEE_HC32F4XX_TIM6U1_IRQ, 0x40U, OSEE_TRUE);
}

void osEE_hc32f4xx_tim_system_timer_handler(void)
{
    OsEE_reg const flags = osEE_hal_begin_nested_primitive();
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    OsEE_reg const base = osEE_hc32f4xx_tim_get_base(0U);

    if (base != 0UL) {
        OSEE_CORTEX_M_REG32(base + OSEE_HC32F4XX_TIM_IRQ_OFFSET) = 0UL;
    }
#if (defined(OSEE_HAS_COUNTERS))
    if ((p_cdb != NULL) && (p_cdb->p_sys_counter_db != NULL)) {
        osEE_counter_increment(p_cdb->p_sys_counter_db);
    }
#else
    (void)p_cdb;
#endif
    osEE_hal_end_nested_primitive(flags);
}
#else
#error Unsupported SOC!
#endif
