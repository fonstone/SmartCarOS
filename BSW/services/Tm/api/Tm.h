/**
 * @file    Tm.h
 * @brief   SmartCarOs 时间管理（Time Manager）。
 */

#ifndef TM_H
#define TM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 微秒时间。 */
typedef uint32 Tm_TimeType;

/** @brief 预定义定时器（1us / 10us / 100us 时基）。 */
typedef uint8 Tm_TimerType;
#define TM_TIMER_1US    ((Tm_TimerType)0U)
#define TM_TIMER_10US   ((Tm_TimerType)1U)
#define TM_TIMER_100US  ((Tm_TimerType)2U)
#define TM_NUM_TIMERS   ((Tm_TimerType)3U)

/** @brief 初始化。 */
void Tm_Init(void);
/** @brief 周期主函数：推进预定义定时器。 */
void Tm_MainFunction(void);

/** @brief 读取当前 1us 计数。 */
Tm_TimeType Tm_GetTime(void);
/** @brief 计算时间跨度（支持回绕）。 */
Std_ReturnType Tm_GetTimeSpan(Tm_TimeType start, Tm_TimeType end,
                              Tm_TimeType *span);
/** @brief 忙等指定微秒数。 */
void Tm_BusyWait(Tm_TimeType microseconds);
/** @brief 读取版本信息。 */
void Tm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：微秒自由运行计数器（目标板实现）。 */
Tm_TimeType Tm_Hal_GetCounterUs(void);

#ifdef __cplusplus
}
#endif

#endif /* TM_H */
