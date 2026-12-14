/**
 * @file    ee_std_stack_monitoring.c
 * @brief   栈监控实现。
 */

#include "ee_std_stack_monitoring.h"

void osEE_stack_init(OsEE_stack *p_tos, OsEE_stack *p_bos)
{
    OsEE_stack *p;

    if ((p_tos == NULL) || (p_bos == NULL) || (p_tos >= p_bos)) {
        return;
    }

    for (p = p_tos; p < p_bos; ++p) {
        *p = OSEE_FILL_PATTERN;
    }
    *p_bos = (OsEE_stack)0U;
}

OsEE_bool osEE_stack_check_overflow(const OsEE_stack *p_tos,
                                  const OsEE_stack *p_bos,
                                  const OsEE_stack *sp)
{
    uint32_t i;

    if ((p_tos == NULL) || (p_bos == NULL) || (sp == NULL)) {
        return OSEE_TRUE;
    }

    if ((sp < p_tos) || (sp > p_bos)) {
        return OSEE_TRUE;
    }

    for (i = 0U; i < OSEE_STACK_CHECK_NUMBER; ++i) {
        if (p_tos[i] != OSEE_FILL_PATTERN) {
            return OSEE_TRUE;
        }
    }
    return OSEE_FALSE;
}

MemSize osEE_stack_get_usage(const OsEE_stack *p_tos,
                             const OsEE_stack *p_bos,
                             const OsEE_stack *sp)
{
    const OsEE_stack *p;

    if ((p_tos == NULL) || (p_bos == NULL) || (sp == NULL) || (p_tos >= p_bos)) {
        return (MemSize)0U;
    }

    /* 从低地址向高地址扫描，找到第一个仍为哨兵的位置即当前使用边界。 */
    for (p = p_tos; p < p_bos; ++p) {
        if (*p != OSEE_FILL_PATTERN) {
            break;
        }
    }

    if (p == p_tos) {
        /* 栈顶哨兵已被覆盖，退化为按 SP 估算。 */
        if ((sp >= p_tos) && (sp <= p_bos)) {
            return (MemSize)((const uint8_t *)p_bos - (const uint8_t *)sp);
        }
        return (MemSize)((const uint8_t *)p_bos - (const uint8_t *)p_tos);
    }

    return (MemSize)((const uint8_t *)p_bos - (const uint8_t *)p);
}

void osEE_stack_update_peak(MemSize *p_peak, const OsEE_stack *p_tos,
                            const OsEE_stack *p_bos, const OsEE_stack *sp)
{
    MemSize usage;

    if (p_peak == NULL) {
        return;
    }

    usage = osEE_stack_get_usage(p_tos, p_bos, sp);
    if (usage > *p_peak) {
        *p_peak = usage;
    }
}
