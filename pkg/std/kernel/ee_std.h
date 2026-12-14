/**
 * @file    ee_std.h
 * @brief   Standard kernel support collector (kernel/std layer).
 *
 * kernel/oo includes this header through ee_kernel.h.  The std layer is
 * self-contained and must remain usable before the AUTOSAR object layer is
 * initialised; it only depends on the HAL contract (ee_hal_*).
 */

#ifndef OSEE_STD_H
#define OSEE_STD_H

#include "ee_std_get_kernel_and_core.h"
#include "ee_std_change_context.h"
#include "ee_std_init_stack.h"
#include "ee_std_stack_monitoring.h"

#endif /* OSEE_STD_H */
