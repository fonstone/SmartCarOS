/**
 * @file    ee_cortex_m_ctx.c
 * @brief   Cortex-M context block helpers.
 *
 * The low-level save/restore macros are implemented in
 * ee_cortex_m_ctx_hal_internal.S.  This file provides C helpers used by
 * startup and dynamic task creation to initialise and inspect OsEE_CTX.
 */

#include "ee_internal.h"

void osEE_cortex_m_ctx_init(OsEE_SCB *p_scb, OsEE_CTX *p_tos)
{
    if (p_scb == NULL) {
        return;
    }
    p_scb->p_tos = p_tos;
    p_scb->p_prev_sp = (OsEE_stack *)p_tos;
    p_scb->stack_usage = (MemSize)0U;
}

void osEE_cortex_m_ctx_init_frame(OsEE_CTX *p_ctx, OsEE_reg entry,
                                  OsEE_reg sp, OsEE_reg control)
{
    if (p_ctx == NULL) {
        return;
    }
    p_ctx->r4 = 0U;
    p_ctx->r5 = 0U;
    p_ctx->r6 = 0U;
    p_ctx->r7 = 0U;
    p_ctx->r8 = 0U;
    p_ctx->r9 = 0U;
    p_ctx->r10 = 0U;
    p_ctx->r11 = 0U;
    p_ctx->lr = entry;
    p_ctx->xpsr = 0x01000000UL;
    p_ctx->sp = sp;
    p_ctx->control = control;
#if (defined(OSEE_CORTEX_M_USE_FPU)) && (OSEE_CORTEX_M_USE_FPU != 0)
    {
        uint32_t i;
        for (i = 0U; i < 16U; ++i) {
            p_ctx->s16_s31[i] = 0U;
        }
    }
#endif
}

void osEE_cortex_m_ctx_get_sp(const OsEE_CTX *p_ctx, OsEE_reg *p_sp,
                              OsEE_reg *p_xpsr)
{
    if (p_ctx == NULL) {
        return;
    }
    if (p_sp != NULL) {
        *p_sp = p_ctx->sp;
    }
    if (p_xpsr != NULL) {
        *p_xpsr = p_ctx->xpsr;
    }
}
