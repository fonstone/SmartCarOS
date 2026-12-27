/**
 * @file    ee_std_stack_monitoring.h
 * @brief   SmartCarOs stack monitoring: sentinel fill, overflow detection,
 *          full-scenario contexts and high-water mark accounting.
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

#ifndef OSEE_STACK_FILL_PATTERN
#define OSEE_STACK_FILL_PATTERN OSEE_FILL_PATTERN
#endif

#ifndef OSEE_STACK_CHECK_NUMBER
#define OSEE_STACK_CHECK_NUMBER 16U
#endif

#ifndef OSEE_STACK_SENTINEL_NUM
#define OSEE_STACK_SENTINEL_NUM OSEE_STACK_CHECK_NUMBER
#endif

/** @brief Supported stack monitoring contexts. */
typedef enum OsEE_StackContextType_tag {
    OSEE_STACK_CONTEXT_TASK = 0,
    OSEE_STACK_CONTEXT_ISR,
    OSEE_STACK_CONTEXT_EXCEPTION,
    OSEE_STACK_CONTEXT_SYSTEM,
    OSEE_STACK_CONTEXT_NUM
} OsEE_StackContextType;

typedef struct OsEE_StackMonitorType_tag {
    const OsEE_stack *p_tos;
    const OsEE_stack *p_bos;
    MemSize peak_bytes;
    uint8_t peak_percent;
    boolean overflow;
    boolean reported;
} OsEE_StackMonitorType;

/** @brief Fill the whole stack with sentinel and set the top marker. */
void osEE_stack_init(OsEE_stack *p_tos, OsEE_stack *p_bos);

/** @brief Software overflow check (bounds + guard sentinels). */
OsEE_bool osEE_stack_check_overflow(const OsEE_stack *p_tos,
                                    const OsEE_stack *p_bos,
                                    const OsEE_stack *sp);

/** @brief Current usage in bytes. */
MemSize osEE_stack_get_usage(const OsEE_stack *p_tos,
                             const OsEE_stack *p_bos,
                             const OsEE_stack *sp);

/** @brief Usage percentage per specification signature. */
uint8_t osEE_stack_calc_usage(const uint8_t *pStackBase, uint32_t stackSize);

/** @brief Update a peak counter from current usage (4-argument form). */
void osEE_stack_update_peak_ptr(MemSize *p_peak, const OsEE_stack *p_tos,
                                const OsEE_stack *p_bos,
                                const OsEE_stack *sp);

/** @brief Update a task's stack peak from its current saved stack pointer. */
void osEE_stack_update_peak_task(TaskType task_id);

/* Compatibility dispatch: supports both the historical 4-argument call and
 * the specification 1-argument task-id form. */
#define OSEE_STACK_PEAK_SELECT(_1, _2, _3, _4, NAME, ...) NAME
#define osEE_stack_update_peak(...) \
    OSEE_STACK_PEAK_SELECT(__VA_ARGS__, \
        osEE_stack_update_peak_ptr, \
        osEE_stack_update_peak_invalid3, \
        osEE_stack_update_peak_invalid2, \
        osEE_stack_update_peak_task)(__VA_ARGS__)

/** @brief HAL stack overflow hook. */
OsEE_bool osEE_hal_stack_check_overflow(const OsEE_stack *p_tos,
                                        const OsEE_stack *p_bos,
                                        const OsEE_stack *sp);

/** @brief HAL stack usage hook. */
MemSize osEE_hal_get_stack_usage(const OsEE_stack *p_tos,
                                 const OsEE_stack *p_bos,
                                 const OsEE_stack *sp);

/** @brief Check the current task stack and update its peak. */
void osEE_stack_monitoring(OsEE_CCB *p_ccb);

/** @brief Lightweight task-switch stack check (bounds + sentinels + peak). */
void osEE_stack_monitoring_light(OsEE_CCB *p_ccb);

/** @brief Full scan over all task/ISR/system/exception stack contexts. */
void osEE_stack_monitoring_all(void);
void osEE_stack_full_scan(void);

/** @brief Accessors used by DFX and monitoring tools. */
MemSize osEE_stack_get_peak(const OsEE_SCB *p_scb);
uint8_t osEE_stack_get_peak_percent(TaskType task);
uint8_t osEE_stack_get_task_peak_percent(TaskType task);

/** @brief Full-scenario ISR/exception/system stack contexts. */
void osEE_stack_init_context(OsEE_StackContextType type,
                             OsEE_stack *p_tos, OsEE_stack *p_bos);
void osEE_stack_register_context(OsEE_StackContextType type,
                                 OsEE_stack *p_tos, OsEE_stack *p_bos);
OsEE_bool osEE_stack_check_context(OsEE_StackContextType type,
                                   const OsEE_stack *sp);
MemSize osEE_stack_get_context_peak(OsEE_StackContextType type);
uint8_t osEE_stack_get_context_peak_percent(OsEE_StackContextType type);

#endif /* OSEE_STD_STACK_MONITORING_H */
