/**
 * @file    ee_cortex_m_irq.c
 * @brief   Cortex-M NVIC and system exception register wrappers.
 */

#include "ee_cortex_m_irq.h"
#include "ee_hal.h"

void osEE_cortex_m_irq_init(void)
{
    uint32_t i;

    for (i = 0U; i < 8U; ++i) {
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_NVIC_ICER0 + (i * 4UL)) = 0xFFFFFFFFUL;
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_NVIC_ICPR0 + (i * 4UL)) = 0xFFFFFFFFUL;
    }
    for (i = 0U; i < OSEE_CORTEX_M_MAX_IRQ_NUM; ++i) {
        OSEE_CORTEX_M_REG8(OSEE_CORTEX_M_NVIC_IPR0 + i) = 0U;
    }
}

void osEE_cortex_m_nvic_set_pri(OsEE_reg irqn, OsEE_isr_prio priority)
{
    if (irqn < OSEE_CORTEX_M_MAX_IRQ_NUM) {
        OSEE_CORTEX_M_REG8(OSEE_CORTEX_M_NVIC_IPR0 + irqn) = (uint8_t)priority;
    }
}

OsEE_isr_prio osEE_cortex_m_nvic_get_pri(OsEE_reg irqn)
{
    if (irqn >= OSEE_CORTEX_M_MAX_IRQ_NUM) {
        return (OsEE_isr_prio)0xFFU;
    }
    return (OsEE_isr_prio)OSEE_CORTEX_M_REG8(OSEE_CORTEX_M_NVIC_IPR0 + irqn);
}

void osEE_cortex_m_nvic_enable_irq(OsEE_reg irqn)
{
    if (irqn < OSEE_CORTEX_M_MAX_IRQ_NUM) {
        OSEE_CORTEX_M_NVIC_INT_ENABLE(irqn);
    }
}

void osEE_cortex_m_nvic_disable_irq(OsEE_reg irqn)
{
    if (irqn < OSEE_CORTEX_M_MAX_IRQ_NUM) {
        OSEE_CORTEX_M_NVIC_INT_DISABLE(irqn);
    }
}

void osEE_cortex_m_nvic_set_pending(OsEE_reg irqn)
{
    if (irqn < OSEE_CORTEX_M_MAX_IRQ_NUM) {
        OSEE_CORTEX_M_NVIC_INT_SET_PENDING(irqn);
    }
}

void osEE_cortex_m_nvic_clear_pending(OsEE_reg irqn)
{
    if (irqn < OSEE_CORTEX_M_MAX_IRQ_NUM) {
        OSEE_CORTEX_M_NVIC_INT_CLEAR_PENDING(irqn);
    }
}

OsEE_bool osEE_cortex_m_nvic_is_enabled(OsEE_reg irqn)
{
    OsEE_reg enable_reg;

    if (irqn >= OSEE_CORTEX_M_MAX_IRQ_NUM) {
        return OSEE_FALSE;
    }
    enable_reg = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_NVIC_ISER0 +
                                     ((irqn >> 5U) * 4UL));
    return ((enable_reg & (1UL << (irqn & 31U))) != 0UL) ? OSEE_TRUE
                                                         : OSEE_FALSE;
}

static uint32_t osEE_cortex_m_shpr_byte_offset(OsEE_reg exception_num)
{
    if ((exception_num < 4U) || (exception_num >= 16U)) {
        return 0xFFFFFFFFUL;
    }
    return (uint32_t)(exception_num - 4U);
}

void osEE_cortex_m_exception_set_pri(OsEE_reg exception_num,
                                     OsEE_isr_prio priority)
{
    uint32_t offset = osEE_cortex_m_shpr_byte_offset(exception_num);

    if (offset != 0xFFFFFFFFUL) {
        OSEE_CORTEX_M_REG8(OSEE_CORTEX_M_SCB_SHPR1 + offset) = (uint8_t)priority;
    }
}

OsEE_isr_prio osEE_cortex_m_exception_get_pri(OsEE_reg exception_num)
{
    uint32_t offset = osEE_cortex_m_shpr_byte_offset(exception_num);

    if (offset == 0xFFFFFFFFUL) {
        return (OsEE_isr_prio)0xFFU;
    }
    return (OsEE_isr_prio)OSEE_CORTEX_M_REG8(OSEE_CORTEX_M_SCB_SHPR1 + offset);
}

static uint32_t osEE_cortex_m_shcsr_fault_bit(OsEE_reg exception_num)
{
    if (exception_num == 4U) {
        return (1UL << 16U);
    }
    if (exception_num == 5U) {
        return (1UL << 17U);
    }
    if (exception_num == 6U) {
        return (1UL << 18U);
    }
    return 0UL;
}

void osEE_cortex_m_exception_enable(OsEE_reg exception_num)
{
    uint32_t bit = osEE_cortex_m_shcsr_fault_bit(exception_num);

    if (bit != 0UL) {
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_SHCSR) |= bit;
    }
}

void osEE_cortex_m_exception_disable(OsEE_reg exception_num)
{
    uint32_t bit = osEE_cortex_m_shcsr_fault_bit(exception_num);

    if (bit != 0UL) {
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_SHCSR) &= ~bit;
    }
}

OsEE_bool osEE_cortex_m_exception_is_enabled(OsEE_reg exception_num)
{
    uint32_t bit = osEE_cortex_m_shcsr_fault_bit(exception_num);

    if (bit != 0UL) {
        return ((OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_SHCSR) & bit) != 0UL)
                   ? OSEE_TRUE
                   : OSEE_FALSE;
    }
    return (exception_num < OSEE_CORTEX_M_OVERALL_EXC_NUM) ? OSEE_TRUE
                                                           : OSEE_FALSE;
}

void osEE_cortex_m_exception_set_pending(OsEE_reg exception_num)
{
    if (exception_num == 14U) {
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_ICSR) = OSEE_CORTEX_M_ICSR_PENDSVSET;
    } else if (exception_num == 15U) {
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_ICSR) = OSEE_CORTEX_M_ICSR_PENDSTSET;
    }
}

void osEE_cortex_m_exception_clear_pending(OsEE_reg exception_num)
{
    if (exception_num == 14U) {
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_ICSR) = OSEE_CORTEX_M_ICSR_PENDSVCLR;
    } else if (exception_num == 15U) {
        OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_ICSR) = OSEE_CORTEX_M_ICSR_PENDSTCLR;
    }
}

void osEE_cortex_m_set_vtor(uintptr_t vector_table)
{
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_VTOR) = (uint32_t)vector_table;
    __asm__ volatile ("dsb\n\tisb" ::: "memory");
}

uintptr_t osEE_cortex_m_get_vtor(void)
{
    return (uintptr_t)OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_VTOR);
}

void osEE_cortex_m_set_priority_grouping(uint32_t prigroup)
{
    uint32_t aircr = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_AIRCR);

    aircr &= ~0x0000FFFFUL;
    aircr |= OSEE_CORTEX_M_AIRCR_VECTKEY;
    aircr |= (prigroup & 0x7UL) << 8U;
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_AIRCR) = aircr;
}

void osEE_cortex_m_system_reset(void)
{
    OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_AIRCR) =
        OSEE_CORTEX_M_AIRCR_VECTKEY | OSEE_CORTEX_M_AIRCR_SYSRESETREQ;
    for (;;) {
        __asm__ volatile ("nop");
    }
}

void osEE_cortex_m_trigger_pendsv(void)
{
    osEE_cortex_m_exception_set_pending((OsEE_reg)14U);
}

void osEE_cortex_m_trigger_pend_sv(void)
{
    osEE_cortex_m_trigger_pendsv();
}
