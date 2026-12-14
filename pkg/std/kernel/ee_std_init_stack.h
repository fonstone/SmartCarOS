/**
 * @file    ee_std_init_stack.h
 * @brief   Standard stack initialization (sentinel filling).
 *
 * Stacks grow downwards in SmartCarOs.  The low-address end (p_tos) is the
 * overflow boundary checked by the stack monitor, while p_bos is the high
 * base of the stack.  Initialization fills the free area with the 0xA5
 * sentinel pattern and stores a zero boundary marker at p_bos.
 */

#ifndef OSEE_STD_INIT_STACK_H
#define OSEE_STD_INIT_STACK_H

#include "ee_cfg.h"
#include "ee_platform_types.h"
#include "ee_api_types.h"
#include "ee_hal.h"
#include "ee_hal_internal_types.h"

#ifndef OSEE_FILL_PATTERN
#define OSEE_FILL_PATTERN       ((OsEE_stack)0xA5A5A5A5A5A5A5A5ULL)
#endif

#ifndef OSEE_STACK_CHECK_NUMBER
#define OSEE_STACK_CHECK_NUMBER 16U
#endif

/**
 * @brief  Fill a full stack with OSEE_FILL_PATTERN and place the boundary
 *         marker at p_bos.
 * @param  p_tos Low-address stack boundary.
 * @param  p_bos High-address stack base (marker word).
 */
void osEE_init_stack(OsEE_stack *p_tos, OsEE_stack *p_bos);

/**
 * @brief  Fill only the unused part of the system stack above the current
 *         stack pointer (StartOS already uses the lower part).
 */
void osEE_init_system_stack(OsEE_stack *p_tos, OsEE_stack *p_bos,
                            const OsEE_stack *p_sp);

/**
 * @brief  Initialize one task stack from its SDB/SCB and reset peak usage.
 */
void osEE_std_init_stack(OsEE_SDB *p_sdb, OsEE_SCB *p_scb);

/**
 * @brief  Initialize all configured task stacks, treating Idle/system
 *         stacks specially so their active startup frames are preserved.
 */
void osEE_std_init_stacks(void);

#endif /* OSEE_STD_INIT_STACK_H */
