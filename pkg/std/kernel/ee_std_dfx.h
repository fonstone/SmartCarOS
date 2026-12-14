/**
 * @file    ee_std_dfx.h
 * @brief   SmartCarOs DFX：寄存器/栈转储与错误上报。
 */

#ifndef OSEE_STD_DFX_H
#define OSEE_STD_DFX_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_DFX))

/** @brief 寄存器快照。 */
typedef struct OsEE_DfxRegistersType_tag {
    uint32_t pc;
    uint32_t sp;
    uint32_t lr;
    uint32_t psr;
    uint32_t cause;
} OsEE_DfxRegistersType;

/** @brief 初始化 DFX。 */
void osEE_dfx_init(void);

/** @brief 转储寄存器。 */
void osEE_dfx_dump_registers(OsEE_DfxRegistersType *regs);

/** @brief 捕获栈内容到缓冲。 */
MemSize osEE_dfx_capture_stack(const OsEE_stack *sp, uint32_t words,
                               OsEE_stack *buffer);

/** @brief 跟踪指定任务栈。 */
void osEE_dfx_task_trace_stack(TaskType task, uint32_t words);

/** @brief 上报错误。 */
void osEE_dfx_report(StatusType error);

/** @brief 弱 HAL 输出钩子。 */
void osEE_dfx_hal_output(const char *tag, uint32_t value);

#endif /* OSEE_HAS_DFX */

#endif /* OSEE_STD_DFX_H */
