/**
 * @file    Fee.h
 * @brief   SmartCarOs Flash EEPROM 仿真（Fee）接口。
 *
 * Fee 在 Fls 的两个 4096 字节扇区上实现双 bank 日志式存储：
 * 每个块以“4 字节记录头 + 数据 + 4 字节记录尾（CRC32）”追加写入，
 * 当前 bank 写满后调用内部 Fee_MigrateData 把有效记录迁移到另一个 bank
 * 并擦除旧 bank（磨损均衡 + 垃圾回收）。RAM 中为每个块保留最新值影子，
 * 读操作不访问 Flash。
 *
 * 所有块使用统一的 16 字节数据长度，与 NvM 的 NV 映像长度一致。
 */

#ifndef FEE_H
#define FEE_H

#include "Std_Types.h"
#include "Bsw_Config.h"
#include "MemIf.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief bank 数量。 */
#define FEE_BANK_COUNT          ((uint8)2U)
/** @brief 单个 bank 大小（字节，支持配置覆盖）。 */
#define FEE_BANK_SIZE           ((uint32)BSW_CFG_FEE_BANK_SIZE)
/** @brief 每块数据长度（字节，含 NvM CRC 映像空间，可配置）。 */
#define FEE_CFG_BLOCK_DATA_LENGTH   ((uint16)BSW_CFG_FEE_BLOCK_DATA_LENGTH)

/** @brief Fee 健康与磨损统计。 */
typedef struct Fee_StatisticsType_tag {
    uint32 ReadCount;
    uint32 WriteCount;
    uint32 EraseCount;
    uint32 GcCount;
    uint32 MigrationFailures;
    uint32 CrcErrors;
    uint32 InvalidRecords;
    uint32 BankSwitches;
    uint32 BankEraseCount[FEE_BANK_COUNT];
} Fee_StatisticsType;

/** @brief Fee 容量与几何信息。 */
typedef struct Fee_CapacityType_tag {
    uint16 MaxBlocks;
    uint16 BlockDataLength;
    uint32 BankSize;
    uint8  BankCount;
} Fee_CapacityType;
/** @brief 记录头长度（字节）。 */
#define FEE_RECORD_HEADER_SIZE      4U
/** @brief 记录尾长度（字节）。 */
#define FEE_RECORD_TAIL_SIZE        4U
/** @brief 最大记录长度（字节）。 */
#define FEE_MAX_RECORD_SIZE \
    (FEE_RECORD_HEADER_SIZE + FEE_CFG_BLOCK_DATA_LENGTH + FEE_RECORD_TAIL_SIZE)

/**
 * @brief  初始化 Fee：扫描两个 bank，重建块影子并擦除备用 bank。
 */
void Fee_Init(void);

/**
 * @brief  快速初始化 Fee：只校验 bank 头，记录扫描延迟到首次访问。
 */
void Fee_FastInit(void);

/**
 * @brief  读取块数据（来自 RAM 影子）。
 * @param  BlockNumber   块号，范围 0..BSW_CFG_FEE_MAX_BLOCK-1。
 * @param  BlockOffset   块内偏移。
 * @param  DataBufferPtr 目标缓冲区。
 * @param  Length        读取长度。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Fee_Read(uint16 BlockNumber, uint16 BlockOffset,
                        uint8 *DataBufferPtr, uint16 Length);

/**
 * @brief  写入整块数据。
 * @param  BlockNumber   块号。
 * @param  DataBufferPtr 源缓冲区，长度固定为 FEE_CFG_BLOCK_DATA_LENGTH。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType Fee_Write(uint16 BlockNumber, const uint8 *DataBufferPtr);

/**
 * @brief  使块失效（追加删除记录）。
 * @param  BlockNumber 块号。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType Fee_Erase(uint16 BlockNumber);

/**
 * @brief  读取 Fee 状态。
 * @return MEMIF_UNINIT/MEMIF_IDLE/MEMIF_BUSY。
 */
uint8 Fee_GetStatus(void);

/**
 * @brief  读取最近作业结果。
 * @return MEMIF_JOB_*。
 */
uint8 Fee_GetJobResult(void);

/**
 * @brief  读取垃圾回收次数。
 * @return 自本次初始化以来的迁移次数。
 */
uint32 Fee_GetGCCount(void);

/**
 * @brief  读取 Fee 健康与磨损统计。
 */
Std_ReturnType Fee_GetStatistics(Fee_StatisticsType *stats);
/** @brief 清零 Fee 统计（保留当前 bank 擦除计数清零）。 */
void Fee_ResetStatistics(void);
/** @brief 读取 Fee 容量与几何配置。 */
Std_ReturnType Fee_GetCapacity(Fee_CapacityType *capacity);

/**
 * @brief  Fee 主函数，推进当前作业。
 */
void Fee_MainFunction(void);

/**
 * @brief  读取版本信息。
 * @param  VersionInfo 输出缓冲区。
 */
void Fee_GetVersionInfo(Std_VersionInfoType *VersionInfo);

#ifdef __cplusplus
}
#endif

#endif /* FEE_H */
