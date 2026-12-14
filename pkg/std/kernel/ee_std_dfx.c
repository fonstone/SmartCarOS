/**
 * @file    ee_std_dfx.c
 * @brief   DFX 实现。
 */

#include "ee_std_dfx.h"

#if (defined(OSEE_HAS_DFX))

#if defined(__GNUC__)
#define OSEE_DFX_WEAK   __attribute__((weak))
#else
#define OSEE_DFX_WEAK
#endif

OSEE_DFX_WEAK void osEE_dfx_hal_output(const char *tag, uint32_t value)
{
    (void)tag;
    (void)value;
}

OSEE_DFX_WEAK OsEE_bool osEE_dfx_hal_get_task_stack(TaskType task,
                                                    OsEE_stack **p_tos,
                                                    OsEE_stack **p_bos)
{
    (void)task;
    (void)p_tos;
    (void)p_bos;
    return OSEE_FALSE;
}

void osEE_dfx_init(void)
{
    /* 预留：清空 DFX 计数器。 */
}

void osEE_dfx_dump_registers(OsEE_DfxRegistersType *regs)
{
    if (regs == NULL) {
        return;
    }
    osEE_dfx_hal_output("pc", regs->pc);
    osEE_dfx_hal_output("sp", regs->sp);
    osEE_dfx_hal_output("lr", regs->lr);
    osEE_dfx_hal_output("psr", regs->psr);
    osEE_dfx_hal_output("cause", regs->cause);
}

MemSize osEE_dfx_capture_stack(const OsEE_stack *sp, uint32_t words,
                               OsEE_stack *buffer)
{
    uint32_t i;

    if ((sp == NULL) || (buffer == NULL)) {
        return 0U;
    }

    for (i = 0U; i < words; ++i) {
        buffer[i] = sp[i];
    }
    return (MemSize)words;
}

void osEE_dfx_task_trace_stack(TaskType task, uint32_t words)
{
    OsEE_stack *p_tos = NULL;
    OsEE_stack *p_bos = NULL;

    if (osEE_dfx_hal_get_task_stack(task, &p_tos, &p_bos) == OSEE_FALSE) {
        osEE_dfx_hal_output("stack_task", (uint32_t)task);
        return;
    }

    if ((p_tos != NULL) && (p_bos != NULL) && (p_bos > p_tos)) {
        uint32_t available = (uint32_t)(p_bos - p_tos);
        if (words > available) {
            words = available;
        }
        (void)osEE_dfx_capture_stack(p_tos, words, p_tos);
        osEE_dfx_hal_output("stack_words", words);
    }
}

void osEE_dfx_report(StatusType error)
{
    osEE_dfx_hal_output("os_error", (uint32_t)error);
}

#endif /* OSEE_HAS_DFX */
