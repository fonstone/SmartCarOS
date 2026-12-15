/**
 * @file    ee_hal.h
 * @brief   Cortex-M HAL support visible to applications.
 */

#ifndef OSEE_HAL_H
#define OSEE_HAL_H

#include "ee_cfg.h"
#include "ee_platform_types.h"
#include "ee_compiler.h"
#include "ee_utils.h"

#if (!defined(__GNUC__))
#error "Cortex-M port currently requires GCC-compatible compiler!"
#endif

#define OSEE_CORTEX_M_REG32(addr) (*(volatile uint32_t *)(uintptr_t)(addr))
#define OSEE_CORTEX_M_REG16(addr) (*(volatile uint16_t *)(uintptr_t)(addr))
#define OSEE_CORTEX_M_REG8(addr)  (*(volatile uint8_t *)(uintptr_t)(addr))

#ifndef OSEE_FILL_PATTERN
#define OSEE_FILL_PATTERN ((OsEE_stack)0xA5A5A5A5A5A5A5A5ULL)
#endif /* !OSEE_FILL_PATTERN */

#define OSEE_FILL_ARRAY(array) \
    = { [0 ... (sizeof(array) / sizeof((array)[0U]) - 1U)] = OSEE_FILL_PATTERN }

OSEE_STATIC_INLINE OsEE_stack *osEE_get_SP(void)
{
    OsEE_stack *sp;
    OsEE_reg control;

    __asm__ volatile ("mrs %0, control" : "=r"(control));
    if ((control & 0x2UL) != 0UL) {
        __asm__ volatile ("mrs %0, psp" : "=r"(sp));
    } else {
        __asm__ volatile ("mrs %0, msp" : "=r"(sp));
    }
    return sp;
}

OSEE_STATIC_INLINE OsEE_core_id osEE_get_curr_core_id(void)
{
#if (defined(OSEE_SINGLECORE))
    return (OsEE_core_id)0U;
#else
    extern OsEE_core_id osEE_cortex_m_core_id(void);
    return osEE_cortex_m_core_id();
#endif
}

OSEE_STATIC_INLINE void osEE_cortex_m_breakpoint(void)
{
    __asm__ volatile ("bkpt #0" ::: "memory");
}

#define DeclareIsr(f)  void f(void)
#define ISR1(f)        void f(void)
#define ISR2(f)        void f(void)

#define OSEE_CORTEX_M_SYSTICK_IRQ   ((OsEE_isr_src_id)15U)
#define OSEE_CORTEX_M_PENDSV_IRQ    ((OsEE_isr_src_id)14U)

#if (defined(OSTICKDURATION)) || (defined(OSEE_HAS_SYSTEM_TIMER))
extern void osEE_cortex_m_system_timer_init(void);
extern void osEE_cortex_m_system_timer_handler(void);
#endif /* OSTICKDURATION || OSEE_HAS_SYSTEM_TIMER */

#endif /* OSEE_HAL_H */
