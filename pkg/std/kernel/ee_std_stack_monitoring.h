/**
 * @file    ee_std_stack_monitoring.h
 * @brief   SmartCarOs software stack monitoring: sentinel fill, overflow
 *          detection and high-water mark (peak) accounting.
 *
 * Stacks grow downwards.  p_tos is the low-address overflow boundary and
 * p_bos is the high-address stack base.  Initialization fills the unused
 * area with OSEE_FILL_PATTERN; runtime checks verify the stack pointer stays
 * inside [p_tos, p_bos] and that the guard sentinels were not overwritten.
 * Scanning the first non-sentinel word from p_tos gives the current usage,
 * which is accumulated into OsEE_SCB::stack_usage as the peak.
 */

#ifndef OSEE_STD_STACK_MONITORING_H
#define OSEE_STD_STACK_MONITORING_H

#include "ee_cfg.h"
#include "ee_platform_types.h"
#include "ee_api_types.h"
#include "ee_hal.h"
#include "ee_kernel_types.h"

#ifndef OSEE_FILL_PATTERN
#define OSEE_FILL_PATTERN       ((OsEE_stack)0xA5A5A5A5A5A5A5A5ULL)
#endif

/** @brief Number of guard words checked at the stack boundary. */
#ifndef OSEE_STACK_CHECK_NUMBER
#define OSEE_STACK_CHECK_NUMBER 16U
#endif

/**
 * @brief  Fill the whole stack with the sentinel and place the boundary
 *         marker at p_bos.
 */
void osEE_stack_init(OsEE_stack *p_tos, OsEE_stack *p_bos);

/**
 * @brief  Software overflow check (ignores OSEE_STACK_CHECK_OVERFLOW_OVERRIDE).
 * @return OSEE_TRUE when overflow is detected.
 */
OsEE_bool osEE_stack_check_overflow(const OsEE_stack *p_tos,
                                    const OsEE_stack *p_bos,
                                    const OsEE_stack *sp);

/** @brief Compatibility helper computing current usage in bytes. */
MemSize osEE_stack_get_usage(const OsEE_stack *p_tos,
                             const OsEE_stack *p_bos,
                             const OsEE_stack *sp);

/** @brief Update a peak counter from current usage. */
void osEE_stack_update_peak(MemSize *p_peak, const OsEE_stack *p_tos,
                            const OsEE_stack *p_bos, const OsEE_stack *sp);

/**
 * @brief  HAL stack overflow hook.
 *
 * The default software implementation is weak; an architecture may define
 * OSEE_STACK_CHECK_OVERFLOW_OVERRIDE and provide a strong implementation
 * (for example a hardware MPU guard check).
 */
OsEE_bool osEE_hal_stack_check_overflow(const OsEE_stack *p_tos,
                                        const OsEE_stack *p_bos,
                                        const OsEE_stack *sp);

/**
 * @brief  HAL stack usage hook.
 *
 * Scans the first non-sentinel word starting at the stack boundary.  Weak
 * default implementation; architectures may provide a faster version.
 */
MemSize osEE_hal_get_stack_usage(const OsEE_stack *p_tos,
                                 const OsEE_stack *p_bos,
                                 const OsEE_stack *sp);

/**
 * @brief  Check the current task stack of a core and update p_scb->stack_usage.
 *
 * Called by the task activation wrapper after the new task stack is active.
 * On overflow the common protection/error path is invoked.
 */
void osEE_stack_monitoring(OsEE_CCB *p_ccb);

/** @brief Accessor used by DFX/monitoring tools. */
MemSize osEE_stack_get_peak(const OsEE_SCB *p_scb);

#endif /* OSEE_STD_STACK_MONITORING_H */
