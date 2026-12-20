/**
 * @file    ee_platform_types.h
 * @brief   Host OS test platform types.
 */

#ifndef OSEE_PLATFORM_TYPES_H
#define OSEE_PLATFORM_TYPES_H

#include "ee_cfg.h"
#include "ee_compiler.h"
#include "ee_utils.h"
#include <stddef.h>
#include <stdint.h>

#ifndef OSEE_STACK_ALIGN_SIZE
#define OSEE_STACK_ALIGN_SIZE       8U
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

#define OSEE_CORE_ID_TYPE       OsEE_core_id
#define OSEE_ISR_SOURCE_TYPE    OsEE_isr_src_id
#define OSEE_TASK_PRIO_TYPE     VAR(unsigned char, TYPEDEF)

typedef uint32_t        OsEE_tick_type;
#ifndef OSEE_TICK_TYPE
#define OSEE_TICK_TYPE      OsEE_tick_type
#endif

#endif /* OSEE_PLATFORM_TYPES_H */
