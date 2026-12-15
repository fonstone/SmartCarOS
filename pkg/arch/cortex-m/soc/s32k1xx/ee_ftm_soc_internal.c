/**
 * @file    ee_ftm_soc_internal.c
 * @brief   NXP S32K1xx FTM timer LUT and driver.
 */

#include "ee_internal.h"
#include "ee_s32k1xx_soc.h"
#include "ee_mcu_irq.h"
#include "ee_ftm_soc_internal.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K1XX)

#define OS_START_SEC_CONST
#include "Os_MemMap.h"
CONST(OsEE_reg, OS_CONST) osEE_ftm_base_address[OSEE_S32K1XX_FTM_DEV_NUM] = {
    OSEE_S32K1XX_FTM0_BASE_ADDRESS,
    OSEE_S32K1XX_FTM1_BASE_ADDRESS,
    OSEE_S32K1XX_FTM2_BASE_ADDRESS,
    OSEE_S32K1XX_FTM3_BASE_ADDRESS,
    OSEE_S32K1XX_FTM4_BASE_ADDRESS,
    OSEE_S32K1XX_FTM5_BASE_ADDRESS,
    OSEE_S32K1XX_FTM6_BASE_ADDRESS,
    OSEE_S32K1XX_FTM7_BASE_ADDRESS
};

CONST(OsEE_reg, OS_CONST)
    osEE_ftm_pcc_clock_base[OSEE_S32K1XX_FTM_DEV_NUM] = {
    OSEE_S32K1XX_PCC_FTM0_BASE,
    OSEE_S32K1XX_PCC_FTM1_BASE,
    OSEE_S32K1XX_PCC_FTM2_BASE,
    OSEE_S32K1XX_PCC_FTM3_BASE,
    OSEE_S32K1XX_PCC_FTM4_BASE,
    OSEE_S32K1XX_PCC_FTM5_BASE,
    OSEE_S32K1XX_PCC_FTM6_BASE,
    OSEE_S32K1XX_PCC_FTM7_BASE
};
#define OS_STOP_SEC_CONST
#include "Os_MemMap.h"

OsEE_reg osEE_s32k1xx_ftm_get_base(uint8_t dev)
{
    if (dev >= OSEE_S32K1XX_FTM_DEV_NUM) {
        return 0UL;
    }
    return osEE_ftm_base_address[dev];
}

void osEE_s32k1xx_ftm_clock_enable(uint8_t dev)
{
    uintptr_t const pcc = (uintptr_t)osEE_ftm_pcc_clock_base[dev];

    if (dev < OSEE_S32K1XX_FTM_DEV_NUM) {
        OSEE_CORTEX_M_REG32(pcc) |= OSEE_S32K1XX_PCC_CGC_BIT;
        (void)OSEE_CORTEX_M_REG32(pcc);
    }
}

void osEE_s32k1xx_ftm_init(void)
{
    uint8_t i;

    for (i = 0U; i < OSEE_S32K1XX_FTM_DEV_NUM; ++i) {
        osEE_s32k1xx_ftm_clock_enable(i);
    }
    osEE_s32k1xx_ftm_clock_enable(0U);
    OSEE_CORTEX_M_REG32(osEE_ftm_base_address[0U] +
                        OSEE_S32K1XX_FTM_MOD_OFFSET) = 0xFFFFUL;
    OSEE_CORTEX_M_REG32(osEE_ftm_base_address[0U] +
                        OSEE_S32K1XX_FTM_SC_OFFSET) = 0x08UL;
}

void osEE_s32k1xx_ftm_set_period(uint8_t dev, uint32_t period)
{
    OsEE_reg const base = osEE_s32k1xx_ftm_get_base(dev);

    if ((base != 0UL) && (period != 0U)) {
        OSEE_CORTEX_M_REG32(base + OSEE_S32K1XX_FTM_MOD_OFFSET) =
            (period - 1U);
        OSEE_CORTEX_M_REG32(base + OSEE_S32K1XX_FTM_CNT_OFFSET) = 0U;
    }
}

void osEE_s32k1xx_ftm_enable_irq(uint8_t dev, OsEE_isr_src_id irq)
{
    OsEE_reg const base = osEE_s32k1xx_ftm_get_base(dev);

    if (base != 0UL) {
        /* FTM SC: TOIE bit 6, clock source bits 0-2 = 1 (system clock). */
        OSEE_CORTEX_M_REG32(base + OSEE_S32K1XX_FTM_SC_OFFSET) |= 0x48UL;
    }
    if (irq >= OSEE_CORTEX_M_OVERALL_EXC_NUM) {
        OsEE_reg const irqn = (OsEE_reg)(irq - OSEE_CORTEX_M_OVERALL_EXC_NUM);
        osEE_cortex_m_nvic_set_pri(irqn,
                                   (OsEE_isr_prio)0x40U);
        osEE_cortex_m_nvic_enable_irq(irqn);
    }
}

void osEE_s32k1xx_ftm_system_timer_init(void)
{
    uint32_t period;

    osEE_s32k1xx_ftm_init();
#if (defined(OSTICKDURATION))
    period = (uint32_t)OSEE_NANO_TO_TICKS((uint64_t)OSTICKDURATION,
                                           (uint64_t)SYSTEM_CLOCK_FRQ);
#else
    period = (uint32_t)(SYSTEM_CLOCK_FRQ / 1000UL);
#endif
    if (period == 0U) {
        period = 1U;
    }
    if (period > 0xFFFFUL) {
        period = 0xFFFFUL;
    }
    osEE_s32k1xx_ftm_set_period(0U, period);
    osEE_s32k1xx_ftm_enable_irq(0U, OSEE_S32K1XX_FTM0_OVF_IRQ);
}

void osEE_s32k1xx_ftm_system_timer_handler(void)
{
    OsEE_CDB *p_cdb = osEE_get_curr_core();
    OsEE_reg const base = osEE_s32k1xx_ftm_get_base(0U);

    /* Clear TOF (bit 7) and increment the kernel counter. */
    OSEE_CORTEX_M_REG32(base + OSEE_S32K1XX_FTM_SC_OFFSET) &= ~0x80UL;
#if (defined(OSEE_HAS_COUNTERS))
    if ((p_cdb != NULL) && (p_cdb->p_sys_counter_db != NULL)) {
        osEE_counter_increment(p_cdb->p_sys_counter_db);
    }
#else
    (void)p_cdb;
#endif
}
#else
#error Unsupported SOC!
#endif
