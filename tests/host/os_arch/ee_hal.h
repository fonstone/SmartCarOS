/**
 * @file    ee_hal.h
 * @brief   Host OS test HAL contract.
 */

#ifndef OSEE_HAL_H
#define OSEE_HAL_H

#include "ee_cfg.h"
#include "ee_platform_types.h"
#include "ee_compiler.h"
#include "ee_utils.h"

#ifndef OSEE_FILL_PATTERN
#define OSEE_FILL_PATTERN ((OsEE_stack)0xA5A5A5A5A5A5A5A5ULL)
#endif

extern OsEE_core_id osEE_test_get_curr_core_id(void);

OSEE_STATIC_INLINE OsEE_core_id osEE_get_curr_core_id(void)
{
    return osEE_test_get_curr_core_id();
}

OSEE_STATIC_INLINE OsEE_stack *osEE_get_SP(void)
{
    return (OsEE_stack *)0;
}

#define DeclareIsr(f)  void f(void)
#define ISR1(f)        void f(void)
#define ISR2(f)        void f(void)

#endif /* OSEE_HAL_H */
