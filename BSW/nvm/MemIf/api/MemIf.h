/**
 * @file    MemIf.h
 * @brief   SmartCarOs 存储设备抽象接口（Memory Abstraction Interface）。
 *
 * MemIf 把 Fee（Flash 模拟 EEPROM）与 Ea（EEPROM 抽象）统一到同一套
 * 设备 ID、状态与作业结果语义，供 NvM 无差别访问。
 */

#ifndef MEMIF_H
#define MEMIF_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Flash 模拟 EEPROM 设备。 */
#define MEMIF_DEVICE_FEE        ((uint8)0U)
/** @brief EEPROM 抽象设备。 */
#define MEMIF_DEVICE_EA         ((uint8)1U)
/** @brief 无效设备 ID。 */
#define MEMIF_DEVICE_INVALID    ((uint8)0xFFU)
/** @brief 设备数量。 */
#define MEMIF_DEVICE_COUNT      ((uint8)2U)

/** @brief 设备未初始化。 */
#define MEMIF_UNINIT            ((uint8)0U)
/** @brief 设备空闲。 */
#define MEMIF_IDLE              ((uint8)1U)
/** @brief 设备忙。 */
#define MEMIF_BUSY              ((uint8)2U)

/** @brief 作业成功。 */
#define MEMIF_JOB_OK            ((uint8)0U)
/** @brief 作业失败。 */
#define MEMIF_JOB_FAILED        ((uint8)1U)
/** @brief 作业排队或执行中。 */
#define MEMIF_JOB_PENDING       ((uint8)2U)
/** @brief 作业被取消。 */
#define MEMIF_JOB_CANCELED      ((uint8)3U)

/** @brief 慢速模式（默认）。 */
#define MEMIF_MODE_SLOW         ((uint8)0U)
/** @brief 快速模式。 */
#define MEMIF_MODE_FAST         ((uint8)1U)

/**
 * @brief  初始化 MemIf 及底层 Fee/Ea 设备。
 */
void MemIf_Init(void);

/**
 * @brief  通过设备读取块数据。
 * @param  DeviceId     设备 ID。
 * @param  BlockNumber  块号。
 * @param  BlockOffset  块内偏移。
 * @param  DataBufferPtr 目标缓冲区。
 * @param  Length       读取长度。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType MemIf_Read(uint8 DeviceId, uint16 BlockNumber,
                          uint16 BlockOffset, uint8 *DataBufferPtr,
                          uint16 Length);

/**
 * @brief  通过设备写入整块数据。
 * @param  DeviceId     设备 ID。
 * @param  BlockNumber  块号。
 * @param  DataBufferPtr 源缓冲区。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType MemIf_Write(uint8 DeviceId, uint16 BlockNumber,
                           const uint8 *DataBufferPtr);

/**
 * @brief  通过设备擦除块。
 * @param  DeviceId    设备 ID。
 * @param  BlockNumber 块号。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType MemIf_Erase(uint8 DeviceId, uint16 BlockNumber);

/**
 * @brief  读取设备状态。
 * @param  DeviceId 设备 ID。
 * @return MEMIF_UNINIT/MEMIF_IDLE/MEMIF_BUSY。
 */
uint8 MemIf_GetStatus(uint8 DeviceId);

/**
 * @brief  读取设备最近作业结果。
 * @param  DeviceId 设备 ID。
 * @return MEMIF_JOB_*。
 */
uint8 MemIf_GetJobResult(uint8 DeviceId);

/**
 * @brief  设置访问模式。
 * @param  Mode MEMIF_MODE_SLOW 或 MEMIF_MODE_FAST。
 */
void MemIf_SetMode(uint8 Mode);

/**
 * @brief  读取当前访问模式。
 * @return MEMIF_MODE_SLOW/MEMIF_MODE_FAST。
 */
uint8 MemIf_GetMode(void);

/**
 * @brief  使块失效（擦除）。
 * @param  DeviceId    设备 ID。
 * @param  BlockNumber 块号。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType MemIf_InvalidateBlock(uint8 DeviceId, uint16 BlockNumber);

/**
 * @brief  推进底层设备作业（供没有独立调度的集成场景调用）。
 */
void MemIf_MainFunction(void);

/**
 * @brief  读取版本信息。
 * @param  VersionInfo 输出缓冲区。
 */
void MemIf_GetVersionInfo(Std_VersionInfoType *VersionInfo);

#ifdef __cplusplus
}
#endif

#endif /* MEMIF_H */
