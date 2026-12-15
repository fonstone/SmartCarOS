/**
 * @file    ee_hal_internal_types.h
 * @brief   Cortex-M HAL internal types and context layout.
 *
 * Hardware automatically stacks r0-r3, r12, LR, PC and xPSR on exception
 * entry.  The OS context therefore saves only the callee-saved state:
 *   R4-R11 (0..31), LR (32), xPSR (36), SP (40), CONTROL (44)
 * and, when OSEE_CORTEX_M_USE_FPU is enabled, S16-S31 (48..111).
 */

#ifndef OSEE_HAL_INTERNAL_TYPES_H
#define OSEE_HAL_INTERNAL_TYPES_H

#include "ee_platform_types.h"
#include "ee_api_types.h"

#define OSEE_CORTEX_M_CTX_OFFSET_R4        0U
#define OSEE_CORTEX_M_CTX_OFFSET_R11       28U
#define OSEE_CORTEX_M_CTX_OFFSET_LR        32U
#define OSEE_CORTEX_M_CTX_OFFSET_XPSR      36U
#define OSEE_CORTEX_M_CTX_OFFSET_SP        40U
#define OSEE_CORTEX_M_CTX_OFFSET_CONTROL   44U
#define OSEE_CORTEX_M_CTX_OFFSET_FPU       48U
#define OSEE_CORTEX_M_CTX_SIZE_NO_FPU      48U
#define OSEE_CORTEX_M_CTX_SIZE_FPU         112U

typedef struct OsEE_CTX_tag {
    OsEE_reg r4;
    OsEE_reg r5;
    OsEE_reg r6;
    OsEE_reg r7;
    OsEE_reg r8;
    OsEE_reg r9;
    OsEE_reg r10;
    OsEE_reg r11;
    OsEE_reg lr;
    OsEE_reg xpsr;
    OsEE_reg sp;
    OsEE_reg control;
#if (defined(OSEE_CORTEX_M_USE_FPU)) && (OSEE_CORTEX_M_USE_FPU != 0)
    OsEE_reg s16_s31[16U];
#endif
} OsEE_CTX;

typedef struct OsEE_SCB_tag {
    OsEE_CTX   *p_tos;
    OsEE_stack *p_prev_sp;
    MemSize     stack_usage;
} OsEE_SCB;

typedef struct OsEE_SDB_tag {
    OsEE_CTX *p_bos;
    size_t    stack_size;
} OSEE_CONST OsEE_SDB;

typedef struct OsEE_HDB_tag {
    OsEE_SDB       *p_sdb;
    OsEE_SCB       *p_scb;
    OsEE_isr_src_id isr2_src;
} OSEE_CONST OsEE_HDB;

typedef struct OsEE_ISR_CTX_tag {
    OsEE_reg r0;
    OsEE_reg r1;
    OsEE_reg r2;
    OsEE_reg r3;
    OsEE_reg r12;
    OsEE_reg lr;
    OsEE_reg pc;
    OsEE_reg xpsr;
} OsEE_ISR_CTX;

typedef enum {
    OSEE_CORTEX_M_ISR_CAT_INVALID = 0U,
    OSEE_CORTEX_M_ISR_CAT_1,
    OSEE_CORTEX_M_ISR_CAT_2
} OsEE_cortex_m_isr_cat;

typedef struct OsEE_cortex_m_hnd_type_tag {
    OsEE_cortex_m_isr_cat cat;
    union {
        void (*p_hnd_func)(void);
        TaskType tid;
    } hnd;
} OsEE_cortex_m_hnd_type;

#define OSEE_ISR2_INLINE OSEE_STATIC_INLINE
#define OSEE_STACK_ATTRIB OSEE_COMPILER_ALIGN(OSEE_STACK_ALIGN_SIZE)
/* Cortex-M context frames do not carry an ERIKA p_ctx chain field. */
#define OSEE_STD_NO_CTX_CHAIN 1

#endif /* OSEE_HAL_INTERNAL_TYPES_H */
