/**
 * @file    ee_cortex_m_irq.h
 * @brief   Cortex-M NVIC and system exception register abstraction.
 */

#ifndef OSEE_CORTEX_M_IRQ_H
#define OSEE_CORTEX_M_IRQ_H

#include "ee_platform_types.h"

#define OSEE_CORTEX_M_SCB_BASE         0xE000ED00UL
#define OSEE_CORTEX_M_SYSTICK_BASE     0xE000E010UL
#define OSEE_CORTEX_M_NVIC_BASE        0xE000E100UL

#define OSEE_CORTEX_M_SCB_ICSR         0xE000ED04UL
#define OSEE_CORTEX_M_SCB_VTOR         0xE000ED08UL
#define OSEE_CORTEX_M_SCB_AIRCR        0xE000ED0CUL
#define OSEE_CORTEX_M_SCB_SCR          0xE000ED10UL
#define OSEE_CORTEX_M_SCB_CCR          0xE000ED14UL
#define OSEE_CORTEX_M_SCB_SHPR1        0xE000ED18UL
#define OSEE_CORTEX_M_SCB_SHPR2        0xE000ED1CUL
#define OSEE_CORTEX_M_SCB_SHPR3        0xE000ED20UL
#define OSEE_CORTEX_M_SCB_SHCSR        0xE000ED24UL
#define OSEE_CORTEX_M_SCB_CFSR         0xE000ED28UL
#define OSEE_CORTEX_M_SCB_HFSR         0xE000ED2CUL
#define OSEE_CORTEX_M_SCB_MMFAR        0xE000ED34UL
#define OSEE_CORTEX_M_SCB_BFAR         0xE000ED38UL
#define OSEE_CORTEX_M_SCB_CPACR        0xE000ED88UL

#define OSEE_CORTEX_M_NVIC_ISER0       0xE000E100UL
#define OSEE_CORTEX_M_NVIC_ICER0       0xE000E180UL
#define OSEE_CORTEX_M_NVIC_ISPR0       0xE000E200UL
#define OSEE_CORTEX_M_NVIC_ICPR0       0xE000E280UL
#define OSEE_CORTEX_M_NVIC_IPR0        0xE000E400UL
#define OSEE_CORTEX_M_NVIC_STIR        0xE000EF00UL

#define OSEE_CORTEX_M_ICSR_PENDSVSET   (1UL << 28U)
#define OSEE_CORTEX_M_ICSR_PENDSVCLR   (1UL << 27U)
#define OSEE_CORTEX_M_ICSR_PENDSTSET   (1UL << 26U)
#define OSEE_CORTEX_M_ICSR_PENDSTCLR   (1UL << 25U)
#define OSEE_CORTEX_M_AIRCR_VECTKEY    (0x05FAUL << 16U)
#define OSEE_CORTEX_M_AIRCR_SYSRESETREQ (1UL << 2U)

#define OSEE_CORTEX_M_NVIC_INT_ENABLE(irqn) \
    (OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_NVIC_ISER0 + \
                         (((uint32_t)(irqn) >> 5U) * 4UL)) = \
     (1UL << ((uint32_t)(irqn) & 31U)))
#define OSEE_CORTEX_M_NVIC_INT_DISABLE(irqn) \
    (OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_NVIC_ICER0 + \
                         (((uint32_t)(irqn) >> 5U) * 4UL)) = \
     (1UL << ((uint32_t)(irqn) & 31U)))
#define OSEE_CORTEX_M_NVIC_INT_SET_PENDING(irqn) \
    (OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_NVIC_ISPR0 + \
                         (((uint32_t)(irqn) >> 5U) * 4UL)) = \
     (1UL << ((uint32_t)(irqn) & 31U)))
#define OSEE_CORTEX_M_NVIC_INT_CLEAR_PENDING(irqn) \
    (OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_NVIC_ICPR0 + \
                         (((uint32_t)(irqn) >> 5U) * 4UL)) = \
     (1UL << ((uint32_t)(irqn) & 31U)))

void osEE_cortex_m_irq_init(void);
void osEE_cortex_m_nvic_set_pri(OsEE_reg irqn, OsEE_isr_prio priority);
OsEE_isr_prio osEE_cortex_m_nvic_get_pri(OsEE_reg irqn);
void osEE_cortex_m_nvic_enable_irq(OsEE_reg irqn);
void osEE_cortex_m_nvic_disable_irq(OsEE_reg irqn);
void osEE_cortex_m_nvic_set_pending(OsEE_reg irqn);
void osEE_cortex_m_nvic_clear_pending(OsEE_reg irqn);
OsEE_bool osEE_cortex_m_nvic_is_enabled(OsEE_reg irqn);

void osEE_cortex_m_exception_set_pri(OsEE_reg exception_num,
                                     OsEE_isr_prio priority);
OsEE_isr_prio osEE_cortex_m_exception_get_pri(OsEE_reg exception_num);
void osEE_cortex_m_exception_enable(OsEE_reg exception_num);
void osEE_cortex_m_exception_disable(OsEE_reg exception_num);
void osEE_cortex_m_exception_set_pending(OsEE_reg exception_num);
void osEE_cortex_m_exception_clear_pending(OsEE_reg exception_num);
OsEE_bool osEE_cortex_m_exception_is_enabled(OsEE_reg exception_num);

void osEE_cortex_m_set_vtor(uintptr_t vector_table);
uintptr_t osEE_cortex_m_get_vtor(void);
void osEE_cortex_m_set_priority_grouping(uint32_t prigroup);
void osEE_cortex_m_system_reset(void);
void osEE_cortex_m_trigger_pendsv(void);

#endif /* OSEE_CORTEX_M_IRQ_H */
