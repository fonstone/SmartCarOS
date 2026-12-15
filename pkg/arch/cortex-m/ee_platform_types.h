/**
 * @file    ee_platform_types.h
 * @brief   Cortex-M platform types and compiler-facing configuration.
 */

#ifndef OSEE_PLATFORM_TYPES_H
#define OSEE_PLATFORM_TYPES_H

#include "ee_cfg.h"
#include "ee_compiler.h"
#include "ee_utils.h"
#include "ee_arch_override.h"
#include <stddef.h>
#include <stdint.h>

#ifndef OSEE_STACK_ALIGN_SIZE
#define OSEE_STACK_ALIGN_SIZE       8U
#endif

#ifndef OSEE_CORTEX_M_OVERALL_EXC_NUM
#define OSEE_CORTEX_M_OVERALL_EXC_NUM 16U
#endif

#ifndef OSEE_CORTEX_M_ISR_PRIO_BITS
#define OSEE_CORTEX_M_ISR_PRIO_BITS   4U
#endif

#ifndef OSEE_CORTEX_M_ISR_PRIO_SHIFT
#define OSEE_CORTEX_M_ISR_PRIO_SHIFT \
    ((uint8_t)(8U - OSEE_CORTEX_M_ISR_PRIO_BITS))
#endif

#define OSEE_CORTEX_M_MAX_IRQ_NUM       240U
#define OSEE_CORTEX_M_MAX_SRC_ID \
    (OSEE_CORTEX_M_OVERALL_EXC_NUM + OSEE_CORTEX_M_MAX_IRQ_NUM)

#ifndef OS_CONST
#define OS_CONST
#endif

/* Cortex-M architecture has a 32-bit tick domain. */
#if defined(OSEE_TICK_TYPE_IS_UINT64)
#error "Cortex-M SoC timers are 32-bit; OSEE_TICK_TYPE_IS_UINT64 is unsupported"
#endif

#ifndef OSEE_BOOL_TYPE
typedef enum {
    OSEE_FALSE = OSEE_M_FALSE,
    OSEE_TRUE = OSEE_M_TRUE
} OsEE_bool;
#define OSEE_BOOL_TYPE OsEE_bool
#endif

#ifndef OSEE_BOOLEAN_TYPE
typedef OsEE_bool boolean;
#define OSEE_BOOLEAN_TYPE boolean
#endif

typedef void *          OsEE_addr;
typedef uint32_t        OsEE_reg;
typedef uint32_t        OsEE_stack;
typedef uint8_t         OsEE_core_id;
typedef uint16_t        OsEE_isr_src_id;
typedef uint8_t         OsEE_isr_prio;
typedef void (*OsEE_void_cb)(void);

extern uint32_t __isr_vector[];
extern uint8_t osee_core0_sys_stack_bottom[];

#define OSEE_CORE_ID_TYPE       OsEE_core_id
#define OSEE_ISR_SOURCE_TYPE    OsEE_isr_src_id
#define OSEE_TASK_PRIO_TYPE     VAR(unsigned char, TYPEDEF)

typedef uint32_t        OsEE_tick_type;
#ifndef OSEE_TICK_TYPE
#define OSEE_TICK_TYPE      OsEE_tick_type
#endif

#ifndef OSEE_CORTEX_M_USE_FPU
#define OSEE_CORTEX_M_USE_FPU   0
#endif

#ifndef OSEE_CORTEX_M_MPU_ENABLE
#if defined(OSEE_HAS_MEMORY_PROTECTION)
#define OSEE_CORTEX_M_MPU_ENABLE 1
#else
#define OSEE_CORTEX_M_MPU_ENABLE 0
#endif
#endif

#endif /* OSEE_PLATFORM_TYPES_H */
