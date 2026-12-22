/**
 * @file    Gpt.h
 * @brief   SmartCarOs 通用定时器驱动（MCAL Gpt）。
 */

#ifndef GPT_H
#define GPT_H

#include "Std_Types.h"
#include "Bsw_Config.h"

/** @brief 定时器通道。 */
typedef uint8 Gpt_ChannelType;
/** @brief 定时器计数值（tick）。 */
typedef uint32 Gpt_ValueType;

/** @brief 初始化 Gpt。 */
void Gpt_Init(void);
/** @brief 查询 Gpt 是否已初始化。 */
boolean Gpt_IsInitialized(void);
/** @brief 反初始化。 */
void Gpt_DeInit(void);
/** @brief 读取已过时间。 */
Gpt_ValueType Gpt_GetTimeElapsed(Gpt_ChannelType Channel);
/** @brief 读取剩余时间。 */
Gpt_ValueType Gpt_GetTimeRemaining(Gpt_ChannelType Channel);
/** @brief 启动一次性定时器。 */
void Gpt_StartTimer(Gpt_ChannelType Channel, Gpt_ValueType Value);
/** @brief 停止定时器。 */
void Gpt_StopTimer(Gpt_ChannelType Channel);
/** @brief 使能通知。 */
Std_ReturnType Gpt_EnableNotification(Gpt_ChannelType Channel);
/** @brief 关闭通知。 */
Std_ReturnType Gpt_DisableNotification(Gpt_ChannelType Channel);
/** @brief 读取版本信息。 */
void Gpt_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief 自由运行计数器（微秒），目标板实现。 */
Gpt_ValueType Gpt_Hal_GetFreeRunningCounter(void);

#endif /* GPT_H */
