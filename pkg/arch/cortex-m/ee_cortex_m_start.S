/* Cortex-M reset vector and startup.
 * Sequence: cpsid i -> init registers -> read core ID -> MSP -> osEE_C_init
 *           -> FPU/VTOR -> main.
 */

    .syntax unified
    .thumb

    .section .isr_vector, "a", %progbits
    .global __isr_vector
__isr_vector:
    .word osee_core0_sys_stack_bottom
    .word Reset_Handler
    .word NMI_Handler
    .word HardFault_Handler
    .word MemManage_Handler
    .word BusFault_Handler
    .word UsageFault_Handler
    .word 0
    .word 0
    .word 0
    .word 0
    .word SVC_Handler
    .word DebugMon_Handler
    .word 0
    .word PendSV_Handler
    .word SysTick_Handler

    .text
    .global Reset_Handler
    .thumb_func
Reset_Handler:
    cpsid i
    /* Clear general purpose registers. */
    movs r0, #0
    movs r1, #0
    movs r2, #0
    movs r3, #0
    /* Read core ID (SoC hook may override; core 0 default). */
    bl osEE_cortex_m_core_id
    /* Set MSP to the core-0 system stack base. */
    ldr r0, =osee_core0_sys_stack_bottom
    msr msp, r0
    /* C runtime init: clear BSS, copy data, kernel data structures. */
    bl osEE_C_init
    /* Initialize memory protection (MPU) before entering application code. */
    bl osEE_cortex_m_mpu_init
    /* Enable FPU CPACR (CP10/CP11 full access) when FPU is present. */
    ldr r0, =0xE000ED88
    ldr r1, [r0]
    orr r1, r1, #(0xF << 20)
    str r1, [r0]
    dsb
    isb
    /* Install vector table. */
    ldr r0, =__isr_vector
    ldr r1, =0xE000ED08
    str r0, [r1]
    dsb
    isb
    /* Application entry. */
    bl main
osEE_start_halt:
    wfi
    b osEE_start_halt
    .size Reset_Handler, .-Reset_Handler

    .weak NMI_Handler
    .thumb_set NMI_Handler, Default_Handler
    .weak HardFault_Handler
    .thumb_set HardFault_Handler, Default_Handler
    .weak MemManage_Handler
    .thumb_set MemManage_Handler, Default_Handler
    .weak BusFault_Handler
    .thumb_set BusFault_Handler, Default_Handler
    .weak UsageFault_Handler
    .thumb_set UsageFault_Handler, Default_Handler
    .weak SVC_Handler
    .thumb_set SVC_Handler, Default_Handler
    .weak DebugMon_Handler
    .thumb_set DebugMon_Handler, Default_Handler
    .weak PendSV_Handler
    .thumb_set PendSV_Handler, Default_Handler
    .weak SysTick_Handler
    .thumb_set SysTick_Handler, Default_Handler
