/**
 * @file    Ea.h
 * @brief   SmartCarOs EEPROM 抽象（Ea）接口。
 *
 * Ea 在 Eep 的 2048 字节空间上实现带块头的块存储。每个块拥有 2 个
 * 实例槽（instance rotation），写入时交替使用两个实例，实例头包含
 * 块号、长度、CRC8、序号与轮转标志；读取时选择序号最新的有效实例。
 *
 * 所有块使用统一的 16 字节数据长度，与 NvM 的 NV 映像长度一致。
 */

#ifndef EA_H
#define EA_H

#include "Std_Types.h"
#include "Bsw_Config.h"
#include "MemIf.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 每块数据长度（字节，含 NvM CRC 映像空间，可配置）。 */
#define EA_CFG_BLOCK_DATA_LENGTH    ((uint16)BSW_CFG_EA_BLOCK_DATA_LENGTH)
/** @brief 每块实例数量。 */
#define EA_INSTANCE_COUNT           ((uint8)BSW_CFG_EA_INSTANCE_COUNT)
/** @brief 区域头长度（字节）。 */
#define EA_AREA_HEADER_SIZE         16U
/** @brief 实例头长度（字节）。 */
#define EA_SLOT_HEADER_SIZE         8U
/** @brief 实例槽长度（字节）。 */
#define EA_SLOT_SIZE                (EA_SLOT_HEADER_SIZE + EA_CFG_BLOCK_DATA_LENGTH)

/** @brief Ea 健康与轮转统计。 */
typedef struct Ea_StatisticsType_tag {
    uint32 ReadCount;
    uint32 WriteCount;
    uint32 EraseCount;
    uint32 VerifyFailures;
    uint32 CrcErrors;
    uint32 InvalidSlots;
    uint32 InstanceSwitches;
    uint32 AreaFormats;
} Ea_StatisticsType;

/** @brief Ea 容量与几何信息。 */
typedef struct Ea_CapacityType_tag {
    uint16 MaxBlocks;
    uint16 BlockDataLength;
    uint8  InstanceCount;
    uint32 TotalSize;
} Ea_CapacityType;

/**
 * @brief  初始化 Ea：校验/建立 EEPROM 区域头与作业状态。
 */
void Ea_Init(void);

/**
 * @brief  读取块数据。
 * @param  BlockNumber   块号，范围 0..BSW_CFG_EA_MAX_BLOCK-1。
 * @param  BlockOffset   块内偏移。
 * @param  DataBufferPtr 目标缓冲区。
 * @param  Length        读取长度。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Ea_Read(uint16 BlockNumber, uint16 BlockOffset,
                       uint8 *DataBufferPtr, uint16 Length);

/**
 * @brief  写入整块数据。
 * @param  BlockNumber   块号。
 * @param  DataBufferPtr 源缓冲区，长度固定为 EA_CFG_BLOCK_DATA_LENGTH。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType Ea_Write(uint16 BlockNumber, const uint8 *DataBufferPtr);

/**
 * @brief  擦除块（写入删除标记实例）。
 * @param  BlockNumber 块号。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType Ea_Erase(uint16 BlockNumber);

/**
 * @brief  读取 Ea 状态。
 * @return MEMIF_UNINIT/MEMIF_IDLE/MEMIF_BUSY。
 */
uint8 Ea_GetStatus(void);

/**
 * @brief  读取最近作业结果。
 * @return MEMIF_JOB_*。
 */
uint8 Ea_GetJobResult(void);

/**
 * @brief  读取 Ea 健康与轮转统计。
 */
Std_ReturnType Ea_GetStatistics(Ea_StatisticsType *stats);
/** @brief 清零 Ea 统计。 */
void Ea_ResetStatistics(void);
/** @brief 读取 Ea 容量与几何配置。 */
Std_ReturnType Ea_GetCapacity(Ea_CapacityType *capacity);

/**
 * @brief  Ea 主函数，推进当前作业。
 */
void Ea_MainFunction(void);

/**
 * @brief  读取版本信息。
 * @param  VersionInfo 输出缓冲区。
 */
void Ea_GetVersionInfo(Std_VersionInfoType *VersionInfo);

#ifdef __cplusplus
}
#endif

#endif /* EA_H */
