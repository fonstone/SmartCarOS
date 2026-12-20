/**
 * @file    ee_hal_internal_types.h
 * @brief   Host OS test internal HAL types.
 */

#ifndef OSEE_HAL_INTERNAL_TYPES_H
#define OSEE_HAL_INTERNAL_TYPES_H

#include "ee_platform_types.h"
#include "ee_api_types.h"

typedef struct OsEE_CTX_tag {
    OsEE_reg r4;
    OsEE_reg r5;
    OsEE_reg r6;
    OsEE_reg r7;
    OsEE_reg lr;
    OsEE_reg xpsr;
    OsEE_reg sp;
    OsEE_reg control;
} OsEE_CTX;

typedef struct OsEE_SCB_tag {
    OsEE_CTX    *p_tos;
    OsEE_stack  *p_prev_sp;
    MemSize      stack_usage;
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

#define OSEE_ISR2_INLINE OSEE_STATIC_INLINE
#define OSEE_STACK_ATTRIB
#define OSEE_STD_NO_CTX_CHAIN 1

#endif /* OSEE_HAL_INTERNAL_TYPES_H */
