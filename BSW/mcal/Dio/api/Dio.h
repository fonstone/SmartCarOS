/**
 * @file    Dio.h
 * @brief   SmartCarOs 数字 I/O 驱动（MCAL Dio）。
 */

#ifndef DIO_H
#define DIO_H

#include "Std_Types.h"
#include "Bsw_Config.h"

/** @brief 通道号。 */
typedef uint16 Dio_ChannelType;
/** @brief 端口号。 */
typedef uint8 Dio_PortType;
/** @brief 通道电平。 */
typedef uint8 Dio_LevelType;
/** @brief 端口电平位图。 */
typedef uint16 Dio_PortLevelType;

#define DIO_LEVEL_LOW       ((Dio_LevelType)0U)
#define DIO_LEVEL_HIGH      ((Dio_LevelType)1U)
#define DIO_CHANNEL_INVALID ((Dio_ChannelType)0xFFFFU)

/** @brief 初始化 Dio。 */
void Dio_Init(void);
/** @brief 读取通道电平。 */
Dio_LevelType Dio_ReadChannel(Dio_ChannelType ChannelId);
/** @brief 写通道电平。 */
void Dio_WriteChannel(Dio_ChannelType ChannelId, Dio_LevelType Level);
/** @brief 翻转通道电平。 */
Dio_LevelType Dio_FlipChannel(Dio_ChannelType ChannelId);
/** @brief 读取端口位图。 */
Dio_PortLevelType Dio_ReadPort(Dio_PortType PortId);
/** @brief 写端口位图。 */
void Dio_WritePort(Dio_PortType PortId, Dio_PortLevelType Level);
/** @brief 读取版本信息。 */
void Dio_GetVersionInfo(Std_VersionInfoType *versioninfo);

/* HAL 钩子：目标板实现（弱符号），主机测试可覆盖。 */
Dio_LevelType Dio_Hal_ReadPin(uint8 port, uint8 pin);
void Dio_Hal_WritePin(uint8 port, uint8 pin, Dio_LevelType level);

#endif /* DIO_H */
