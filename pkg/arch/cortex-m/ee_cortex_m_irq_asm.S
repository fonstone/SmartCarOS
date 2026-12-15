/* Cortex-M exception entry and ISR dispatch glue. */

    .syntax unified
    .thumb

    .text

    .global Default_Handler
    .thumb_func
Default_Handler:
    b osEE_cortex_m_default_exception

    .global HardFault_Handler
    .thumb_func
HardFault_Handler:
    b osEE_cortex_m_hardfault_handler

    .global PendSV_Handler
    .thumb_func
PendSV_Handler:
    b osEE_cortex_m_pendsv_handler

    .global SysTick_Handler
    .thumb_func
SysTick_Handler:
    b osEE_cortex_m_systick_isr

    .global osEE_cortex_m_irq_asm
    .thumb_func
osEE_cortex_m_irq_asm:
    /* IPSR gives the active exception number; external IRQs start at 16. */
    mrs r0, ipsr
    subs r0, r0, #16
    b osEE_cortex_m_irqstub

    .global osEE_cortex_m_isr1_asm
    .thumb_func
osEE_cortex_m_isr1_asm:
    mrs r0, ipsr
    subs r0, r0, #16
    b osEE_cortex_m_isr1_stub

    .global osEE_cortex_m_isr2_asm
    .thumb_func
osEE_cortex_m_isr2_asm:
    /* r0 already carries TaskType tid when called from vector stub. */
    b osEE_cortex_m_isr2_stub

    .global osEE_cortex_m_ctx_restore_asm
    .thumb_func
osEE_cortex_m_ctx_restore_asm:
    b osEE_hal_restore_ctx
