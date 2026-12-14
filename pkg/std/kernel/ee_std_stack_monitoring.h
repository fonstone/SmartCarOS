/**
 * @file    ee_std_stack_monitoring.h
 * @brief   SmartCarOs 软件栈监控：哨兵填充、溢出检测、峰值统计。
 *
 * 栈向下增长，栈底低地址为 p_tos，高地址为 p_bos。初始化时把未使用区
 * 填充 OSEE_FILL_PATTERN；运行期检查栈顶哨兵是否被改写，并从栈顶扫描
 * 第一个非哨兵字得到使用量峰值。
 */

#ifndef OSEE_STD_STACK_MONITORING_H
#define OSEE_STD_STACK_MONITORING_H

#include "ee_cfg.h"
#include "ee_platform_types.h"
#include "ee_api_types.h"
#include "ee_hal.h"

#ifndef OSEE_FILL_PATTERN
#define OSEE_FILL_PATTERN       ((OsEE_stack)0xA5A5A5A5U)
#endif

/** @brief 栈检查哨兵字数。 */
#ifndef OSEE_STACK_CHECK_NUMBER
#define OSEE_STACK_CHECK_NUMBER 16U
#endif

/**
 * @brief  用哨兵填充整个栈，并把栈底置 0。
 * @param  p_tos 栈顶（低地址）。
 * @param  p_bos 栈底（高地址）。
 */
void osEE_stack_init(OsEE_stack *p_tos, OsEE_stack *p_bos);

/**
 * @brief  检查栈是否溢出。
 * @param  p_tos 栈顶。
 * @param  p_bos 栈底。
 * @param  sp    当前栈指针。
 * @return OSEE_TRUE 表示溢出。
 */
OsEE_bool osEE_stack_check_overflow(const OsEE_stack *p_tos,
                                  const OsEE_stack *p_bos,
                                  const OsEE_stack *sp);

/**
 * @brief  计算当前栈使用量（字节）。
 * @param  p_tos 栈顶。
 * @param  p_bos 栈底。
 * @param  sp    当前栈指针。
 * @return 已使用字节数。
 */
MemSize osEE_stack_get_usage(const OsEE_stack *p_tos,
                             const OsEE_stack *p_bos,
                             const OsEE_stack *sp);

/**
 * @brief  更新峰值使用量。
 * @param  p_peak     记录的峰值指针。
 * @param  p_tos      栈顶。
 * @param  p_bos      栈底。
 * @param  sp         当前栈指针。
 */
void osEE_stack_update_peak(MemSize *p_peak, const OsEE_stack *p_tos,
                            const OsEE_stack *p_bos, const OsEE_stack *sp);

#endif /* OSEE_STD_STACK_MONITORING_H */
