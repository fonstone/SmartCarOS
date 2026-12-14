/**
 * @file    SchM.h
 * @brief   SmartCarOs BSW 调度器接口（BSW Scheduler）。
 *
 * 提供 BSW 主函数周期调度与互斥区进入/退出。目标板由 OS 适配层实现
 * SchM_Hal_EnterExclusive/ExitExclusive；主机测试使用默认空实现。
 */

#ifndef SCHM_H
#define SCHM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 互斥区编号。 */
typedef uint8 SchM_ExclusiveAreaType;

/**
 * @brief  初始化 BSW 调度器。
 */
void SchM_Init(void);

/**
 * @brief  反初始化。
 */
void SchM_Deinit(void);

/**
 * @brief  周期主函数：按固定顺序调用各 BSW 模块 MainFunction。
 */
void SchM_MainFunction(void);

/**
 * @brief  进入互斥区。
 */
void SchM_Enter_Exclusive(SchM_ExclusiveAreaType area);

/**
 * @brief  退出互斥区。
 */
void SchM_Exit_Exclusive(SchM_ExclusiveAreaType area);

/**
 * @brief  HAL 钩子：进入临界区（目标板实现，弱符号）。
 */
void SchM_Hal_EnterExclusive(SchM_ExclusiveAreaType area);

/**
 * @brief  HAL 钩子：退出临界区（目标板实现，弱符号）。
 */
void SchM_Hal_ExitExclusive(SchM_ExclusiveAreaType area);

#ifdef __cplusplus
}
#endif

#endif /* SCHM_H */
