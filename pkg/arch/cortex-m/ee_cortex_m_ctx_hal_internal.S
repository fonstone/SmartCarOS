/* Cortex-M context save/restore primitives.
 *
 * OsEE_CTX layout (see ee_hal_internal_types.h):
 *   [R4-R11] @ 0..28, [LR] @ 32, [xPSR] @ 36,
 *   [SP] @ 40, [CONTROL] @ 44, optional [S16-S31] @ 48..111.
 * Hardware already stacked r0-r3/r12/LR/PC/xPSR on exception entry.
 */

    .syntax unified
    .thumb

    .equ CTX_R4_OFFSET,        0
    .equ CTX_R11_OFFSET,       28
    .equ CTX_LR_OFFSET,        32
    .equ CTX_XPSR_OFFSET,      36
    .equ CTX_SP_OFFSET,        40
    .equ CTX_CONTROL_OFFSET,   44
    .equ CTX_FPU_OFFSET,       48
    .equ CTX_SIZE_NO_FPU,      48
    .equ CTX_SIZE_FPU,         112

    .equ SCB_P_TOS_OFFSET,     0
    .equ SCB_P_PREV_SP_OFFSET, 4

    .macro osEE_hal_save_vcontext_m
        /* Reserve the full OsEE_CTX frame and store callee-saved state. */
        sub sp, sp, #CTX_SIZE_NO_FPU
        str r4, [sp, #0]
        str r5, [sp, #4]
        str r6, [sp, #8]
        str r7, [sp, #12]
        str r8, [sp, #16]
        str r9, [sp, #20]
        str r10, [sp, #24]
        str r11, [sp, #28]
        str lr, [sp, #CTX_LR_OFFSET]
        mrs r3, xpsr
        str r3, [sp, #CTX_XPSR_OFFSET]
        add r3, sp, #CTX_SIZE_NO_FPU
        str r3, [sp, #CTX_SP_OFFSET]
        mrs r3, control
        str r3, [sp, #CTX_CONTROL_OFFSET]
        /* Record the saved frame in both SCB stack pointers. */
        str sp, [r2, #SCB_P_TOS_OFFSET]
        str sp, [r2, #SCB_P_PREV_SP_OFFSET]
    .endm

    .macro osEE_hal_save_vcontext_fpu_m
        /* Optional FPU extension: save S16-S31 when CONTROL.FPCA is set. */
        mrs r3, control
        tst r3, #0x4
        it ne
        vstmiane r12!, {s16-s31}
    .endm

    .macro osEE_hal_restore_vcontext_m
        ldr sp, [r1, #SCB_P_PREV_SP_OFFSET]
        cmp sp, #0
        bne 1f
        ldr sp, [r1, #SCB_P_TOS_OFFSET]
1:
        ldr r12, [sp, #CTX_SP_OFFSET]
        ldr r3, [sp, #CTX_CONTROL_OFFSET]
        msr control, r3
        isb
        ldmia sp!, {r4-r11, lr}
        mov sp, r12
    .endm

    .global osEE_hal_save_ctx_and_restore_ctx
    .thumb_func
osEE_hal_save_ctx_and_restore_ctx:
    /* r0 = p_to_tdb, r1 = p_to_scb, r2 = p_from_scb */
    osEE_hal_save_vcontext_m
    b osEE_hal_restore_ctx

    .global osEE_hal_restore_ctx
    .global osEE_arch_restore_ctx
    .thumb_func
osEE_hal_restore_ctx:
osEE_arch_restore_ctx:
    /* r0 = p_to_tdb, r1 = p_to_scb */
    osEE_hal_restore_vcontext_m
    b osEE_scheduler_task_wrapper_restore

    .global osEE_hal_save_ctx_and_ready2stacked
    .thumb_func
osEE_hal_save_ctx_and_ready2stacked:
    /* r0 = p_to_tdb, r1 = p_to_scb, r2 = p_from_scb */
    osEE_hal_save_vcontext_m
    b osEE_hal_ready2stacked

    .global osEE_hal_ready2stacked
    .global osEE_arch_ready2stacked
    .thumb_func
osEE_hal_ready2stacked:
osEE_arch_ready2stacked:
    /* r0 = p_to_tdb, r1 = p_to_scb; first run constructs a fresh frame. */
    ldr r2, [r1, #SCB_P_PREV_SP_OFFSET]
    cmp r2, #0
    bne osEE_ready_use_prev
    ldr r2, [r1, #SCB_P_TOS_OFFSET]
osEE_ready_use_prev:
    msr msp, r2
    b osEE_scheduler_task_wrapper_run

    .global osEE_hal_terminate_ctx
    .thumb_func
osEE_hal_terminate_ctx:
    /* r0 = p_term_scb, r1 = kernel_cb */
    ldr sp, [r0, #SCB_P_PREV_SP_OFFSET]
    cmp sp, #0
    bne osEE_term_have_sp
    ldr sp, [r0, #SCB_P_TOS_OFFSET]
osEE_term_have_sp:
    bx r1
