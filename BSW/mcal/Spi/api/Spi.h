/**
 * @file    Spi.h
 * @brief   SmartCarOs 串行外设接口驱动（MCAL Spi）。
 */

#ifndef SPI_H
#define SPI_H

#include "Std_Types.h"
#include "Bsw_Config.h"

/** @brief 通道号。 */
typedef uint8 Spi_ChannelType;
/** @brief 作业号。 */
typedef uint8 Spi_JobType;
/** @brief 序列号。 */
typedef uint8 Spi_SequenceType;
/** @brief 数据宽度。 */
typedef uint8 Spi_DataBufferType;
/** @brief 模块状态。 */
typedef uint8 Spi_StatusType;

#define SPI_UNINIT  ((Spi_StatusType)0U)
#define SPI_IDLE    ((Spi_StatusType)1U)
#define SPI_BUSY    ((Spi_StatusType)2U)

/** @brief 初始化 Spi。 */
void Spi_Init(void);
/** @brief 反初始化。 */
void Spi_DeInit(void);
/** @brief 写 IB 缓冲。 */
Std_ReturnType Spi_WriteIB(Spi_ChannelType Channel,
                           const Spi_DataBufferType *DataBufferPtr);
/** @brief 读 IB 缓冲。 */
Std_ReturnType Spi_ReadIB(Spi_ChannelType Channel,
                          Spi_DataBufferType *DataBufferPointer);
/** @brief 同步传输一个序列。 */
Std_ReturnType Spi_SyncTransmit(Spi_SequenceType Sequence);
/** @brief 异步传输一个序列（在当前实现中同步完成）。 */
Std_ReturnType Spi_AsyncTransmit(Spi_SequenceType Sequence);
/** @brief 读取模块状态。 */
Spi_StatusType Spi_GetStatus(void);
/** @brief 读取版本信息。 */
void Spi_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：一次全双工传输（目标板实现）。 */
Std_ReturnType Spi_Hal_Transfer(uint8 channel, const uint8 *tx, uint8 *rx,
                                uint16 length);

#endif /* SPI_H */
