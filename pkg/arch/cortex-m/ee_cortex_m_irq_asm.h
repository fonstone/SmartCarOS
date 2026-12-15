/**
 * @file    ee_cortex_m_irq_asm.h
 * @brief   Cortex-M assembly/ISR dispatch declarations.
 */

#ifndef OSEE_CORTEX_M_IRQ_ASM_H
#define OSEE_CORTEX_M_IRQ_ASM_H

#include "ee_platform_types.h"

void osEE_cortex_m_dispatch_isr(OsEE_isr_src_id source_id);
void osEE_cortex_m_default_exception(void);
void osEE_cortex_m_isr_common_entry(OsEE_isr_src_id source_id);
void osEE_cortex_m_pendsv_handler(void);
void osEE_cortex_m_systick_isr(void);
void osEE_cortex_m_hardfault_handler(void);

#endif /* OSEE_CORTEX_M_IRQ_ASM_H */
