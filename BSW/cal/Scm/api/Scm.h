/**
 * @file    Scm.h
 * @brief   SmartCarOs 运行监控（SmartCar Monitor）。
 *
 * Scm 采集 CPU 负载、任务栈占用、ISR 计数、上下文切换与性能采样，
 * 并转发 Dfs 的 DFX 计数。OS 相关数据由目标板通过弱 HAL 钩子提供，
 * 主机侧内置确定性模拟值，便于单元测试。
 */

#ifndef SCM_H
#define SCM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/*==============================================================================
 * 规模配置
 *============================================================================*/
/** @brief 性能采样环形缓冲深度。 */
#define SCM_PERF_SAMPLE_COUNT           ((uint8)16U)
/** @brief 受监控任务数量上限。 */
#define SCM_MAX_TASK                    ((uint8)8U)
/** @brief 受监控 ISR 数量上限。 */
#define SCM_MAX_IRQ                     ((uint8)16U)
/** @brief CPU 负载默认阈值（百分比）。 */
#define SCM_DEFAULT_CPU_LOAD_THRESHOLD  ((uint8)80U)
/** @brief 持续过载时的重复上报间隔（主函数周期数）。 */
#define SCM_OVERLOAD_REPORT_INTERVAL    ((uint8)100U)
/** @brief CPU 过载日志事件 ID。 */
#define SCM_EVENT_CPU_OVERLOAD          ((uint16)0x0501U)

/*==============================================================================
 * 公开 API
 *============================================================================*/
/** @brief 初始化监控模块并建立 HAL 计数基线。 */
void Scm_Init(void);
/** @brief 反初始化监控模块并清零全部统计。 */
void Scm_DeInit(void);
/** @brief 周期主函数：刷新 CPU 负载、调度统计、ISR 计数与性能采样。 */
void Scm_MainFunction(void);

/**
 * @brief  读取最近一个周期计算的 CPU 负载。
 * @param  percent 输出百分比（0..100）。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_GetCpuLoad(uint8 *percent);

/**
 * @brief  读取指定任务的栈使用量。
 * @param  taskId 任务号。
 * @param  bytes  输出字节数。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_GetTaskStackUsage(uint8 taskId, uint32 *bytes);

/**
 * @brief  读取指定中断的累计触发次数。
 * @param  irqId 中断号。
 * @param  count 输出累计次数。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_GetIsrCount(uint8 irqId, uint32 *count);

/**
 * @brief  读取调度统计。
 * @param  contextSwitches 输出累计上下文切换次数。
 * @param  readyQueueMax   输出就绪队列峰值。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_GetSchedulingStats(uint32 *contextSwitches,
                                      uint32 *readyQueueMax);

/**
 * @brief  转发读取 Dfs 的 DFX 计数。
 * @param  counterId 计数编号。
 * @param  value     输出计数值。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_ReadDfxCounter(uint16 counterId, uint32 *value);

/**
 * @brief  读取性能采样。
 * @param  index  0 表示最新一次采样。
 * @param  cycles 输出 CPU 周期数（以 tick 增量近似）。
 * @return E_OK 表示该采样有效。
 */
Std_ReturnType Scm_GetPerfSample(uint8 index, uint32 *cycles);

/**
 * @brief  设置 CPU 负载上报阈值。
 * @param  percent 百分比（0..100）。
 * @return E_OK 表示设置成功。
 */
Std_ReturnType Scm_SetCpuLoadThreshold(uint8 percent);

/** @brief 读取版本信息。 */
void Scm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/*==============================================================================
 * HAL 弱钩子（目标板覆盖，主机侧提供模拟实现）
 *============================================================================*/
/** @brief HAL：累计空闲 tick 数。 */
uint32 Scm_Hal_GetIdleTicks(void);
/** @brief HAL：累计总 tick 数。 */
uint32 Scm_Hal_GetTotalTicks(void);
/** @brief HAL：指定中断的累计触发次数。 */
uint32 Scm_Hal_GetIsrCount(uint8 irqId);
/** @brief HAL：指定任务的栈使用字节数。 */
uint32 Scm_Hal_GetTaskStackUsage(uint8 taskId);
/** @brief HAL：累计上下文切换次数（调度统计扩展钩子）。 */
uint32 Scm_Hal_GetContextSwitchCount(void);
/** @brief HAL：就绪队列当前峰值（调度统计扩展钩子）。 */
uint32 Scm_Hal_GetReadyQueueMax(void);

#ifdef __cplusplus
}
#endif

#endif /* SCM_H */
