/**
 * @file    NvM.h
 * @brief   SmartCarOs NVRAM 管理器（NvM）接口。
 *
 * NvM 管理静态配置的 NV 块：每个块在 RAM 中有固定基址，在 Fee/Ea 上有
 * 固定 16 字节 NV 映像（块数据 + CRC + 0xFF 填充）。单块读写通过
 * 优先级队列与状态机异步执行：组映像 -> 计算 CRC -> MemIf 写 ->
 * 等待结果 -> 回读校验 -> 冗余副本 -> 回调。
 */

#ifndef NVM_H
#define NVM_H

#include "Std_Types.h"
#include "Bsw_Config.h"
#include "MemIf.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 请求成功。 */
#define NVM_REQ_OK                  ((uint8)0U)
/** @brief 请求失败。 */
#define NVM_REQ_NOT_OK              ((uint8)1U)
/** @brief 请求排队或执行中。 */
#define NVM_REQ_PENDING             ((uint8)2U)
/** @brief 读出的数据 CRC 校验失败。 */
#define NVM_REQ_INTEGRITY_FAILED    ((uint8)3U)
/** @brief 块被跳过（写保护/仅写一次/未选择）。 */
#define NVM_REQ_BLOCK_SKIPPED       ((uint8)4U)
/** @brief 已从 ROM 默认值恢复。 */
#define NVM_REQ_RESTORED_FROM_ROM   ((uint8)5U)

/** @brief 不计算 CRC。 */
#define NVM_CRC_NONE                ((uint8)0U)
/** @brief CRC8（1 字节）。 */
#define NVM_CRC_8                   ((uint8)1U)
/** @brief CRC16（2 字节）。 */
#define NVM_CRC_16                  ((uint8)2U)
/** @brief CRC32（4 字节）。 */
#define NVM_CRC_32                  ((uint8)3U)

/** @brief NV 映像长度（字节），必须与 Fee/Ea 块数据长度一致。 */
#define NVM_CFG_IMAGE_LENGTH        16U
/** @brief 允许的最大块数据长度（保证数据 + 4 字节 CRC 不超映像）。 */
#define NVM_CFG_MAX_BLOCK_LENGTH    12U
/** @brief 进入立即队列的优先级阈值。 */
#define NVM_CFG_IMMEDIATE_PRIORITY  10U
/** @brief 无冗余设备。 */
#define NVM_REDUNDANCY_NONE         ((uint8)0xFFU)
/** @brief 最大重试次数。 */
#define NVM_CFG_RETRY_LIMIT         100U

/** @brief 多块数据集配置：块 25 为 12 字节提交头，块 26..31 为 6 个 12 字节数据块。 */
#define NVM_CFG_DATASET_COUNT        ((uint8)1U)
#define NVM_CFG_DATASET_HEADER_BLOCK ((uint16)25U)
#define NVM_CFG_DATASET_DATA_BASE    ((uint16)26U)
#define NVM_CFG_DATASET_DATA_BLOCKS  ((uint8)6U)
#define NVM_CFG_DATASET_MAX_LENGTH   ((uint16)(NVM_CFG_DATASET_DATA_BLOCKS * NVM_CFG_MAX_BLOCK_LENGTH))
#define NVM_CFG_DATASET_MAGIC        ((uint32)0x44533131UL) /* 'DS11' */
#define NVM_CFG_MAX_SET_BLOCKS       ((uint8)20U)

#if ((NVM_CFG_MAX_BLOCK_LENGTH + 4U) > NVM_CFG_IMAGE_LENGTH)
#error "NvM: NV image length must cover block data plus CRC32"
#endif

/** @brief 单块作业完成回调。 */
typedef void (*NvM_BlockCallbackType)(uint16 BlockId, uint8 RequestResult);

/** @brief NV 块描述符。 */
typedef struct NvM_BlockDescriptorType_tag {
    uint16 BlockId;                       /**< 块标识（MemIf 块号）。 */
    uint16 NvBlockLength;                 /**< RAM 块长度（字节）。 */
    void *NvBlockBaseAddress;             /**< RAM 块默认基址。 */
    const void *RomBlockAddress;          /**< ROM 默认值地址，可为 NULL。 */
    uint8 DeviceId;                       /**< MEMIF_DEVICE_FEE/EA。 */
    uint8 CrcType;                        /**< NVM_CRC_*。 */
    uint8 BlockPriority;                  /**< 优先级，越大越先执行。 */
    boolean WriteProt;                    /**< 写保护。 */
    boolean WriteBlockOnce;               /**< 仅允许写一次。 */
    boolean CalcRamBlockCrc;              /**< 是否计算并缓存 RAM 块 CRC。 */
    boolean SelectBlockForReadAll;        /**< 是否参与 ReadAll。 */
    boolean SelectBlockForWriteAll;       /**< 是否参与 WriteAll。 */
    uint8 RedundantDeviceId;              /**< 冗余副本设备，NVM_REDUNDANCY_NONE 表示无。 */
    uint16 RedundantBlockId;              /**< 冗余副本块号。 */
    NvM_BlockCallbackType SingleBlockCallback; /**< 完成回调，可为 NULL。 */
} NvM_BlockDescriptorType;

/** @brief 数据集描述符。 */
typedef struct NvM_DatasetDescriptorType_tag {
    uint16 DatasetId;
    uint16 HeaderBlockId;
    uint16 DataBlockIds[NVM_CFG_DATASET_DATA_BLOCKS];
    uint8  DataBlockCount;
    uint16 MaxLength;
} NvM_DatasetDescriptorType;

/** @brief 顺序写入块集合项（用于多块原子提交，最后一块为提交块）。 */
typedef struct NvM_WriteSetEntryType_tag {
    uint16 BlockId;
    const void *SrcPtr;
} NvM_WriteSetEntryType;

/** @brief NvM 运行统计。 */
typedef struct NvM_StatisticsType_tag {
    uint32 ReadRequests;
    uint32 WriteRequests;
    uint32 ReadCompleted;
    uint32 WriteCompleted;
    uint32 ReadFailures;
    uint32 WriteFailures;
    uint32 QueueRejects;
    uint32 QueueHighWater;
    uint32 Retries;
    uint32 VerifyFailures;
    uint32 BlockSetCommits;
    uint32 DatasetWrites;
    uint32 DatasetReads;
} NvM_StatisticsType;

/** @brief NvM 队列水位。 */
typedef struct NvM_QueueInfoType_tag {
    uint16 StandardDepth;
    uint16 ImmediateDepth;
    uint16 StandardCount;
    uint16 ImmediateCount;
    uint16 HighWater;
    boolean BlockSetActive;
} NvM_QueueInfoType;

/** @brief 单块运行状态查询结果。 */
typedef struct NvM_BlockStatusType_tag {
    uint8   RequestResult;
    uint16  BlockLength;
    boolean Pending;
    boolean RamChanged;
    boolean WrittenOnce;
    boolean ShadowValid;
} NvM_BlockStatusType;

/** @brief 默认块配置表。 */
extern const NvM_BlockDescriptorType NvM_BlockConfig[];
/** @brief 默认块配置数量。 */
extern const uint16 NvM_BlockConfigCount;
/** @brief 默认数据集配置表。 */
extern const NvM_DatasetDescriptorType NvM_DatasetConfig[];
/** @brief 默认数据集配置数量。 */
extern const uint16 NvM_DatasetConfigCount;

/**
 * @brief  初始化 NvM（同时初始化 MemIf 及底层 Fee/Ea）。
 */
void NvM_Init(void);

/**
 * @brief  NvM 主函数，每个周期推进一个作业步骤。
 */
void NvM_MainFunction(void);

/**
 * @brief  启动 ReadAll：按配置依次读取所有选中的块。
 * @return E_OK 表示已启动。
 */
Std_ReturnType NvM_ReadAll(void);

/**
 * @brief  启动 WriteAll：按配置依次写入所有选中的块。
 * @return E_OK 表示已启动。
 */
Std_ReturnType NvM_WriteAll(void);

/**
 * @brief  异步读取单块。
 * @param  BlockId    块标识。
 * @param  NvM_DstPtr 目标缓冲区，NULL 表示使用配置的 RAM 块基址。
 * @return E_OK 表示请求已入队。
 */
Std_ReturnType NvM_ReadBlock(uint16 BlockId, void *NvM_DstPtr);

/**
 * @brief  异步写入单块。
 * @param  BlockId    块标识。
 * @param  NvM_SrcPtr 源缓冲区，NULL 表示使用配置的 RAM 块基址。
 * @return E_OK 表示请求已入队。
 */
Std_ReturnType NvM_WriteBlock(uint16 BlockId, const void *NvM_SrcPtr);

/**
 * @brief  把 ROM 默认值恢复到 RAM 块。
 * @param  BlockId    块标识。
 * @param  NvM_DstPtr 目标缓冲区，NULL 表示使用配置的 RAM 块基址。
 * @return E_OK 表示恢复成功。
 */
Std_ReturnType NvM_RestoreBlockDefaults(uint16 BlockId, void *NvM_DstPtr);

/**
 * @brief  异步擦除 NV 块。
 * @param  BlockId 块标识。
 * @return E_OK 表示请求已入队。
 */
Std_ReturnType NvM_EraseNvBlock(uint16 BlockId);

/**
 * @brief  读取块最近一次请求结果。
 * @param  BlockId           块标识。
 * @param  RequestResultPtr  结果输出。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType NvM_GetErrorStatus(uint16 BlockId, uint8 *RequestResultPtr);

/**
 * @brief  设置 RAM 块“已修改”状态。
 * @param  BlockId      块标识。
 * @param  BlockChanged TRUE 表示 RAM 内容已修改。
 * @return E_OK 表示设置成功。
 */
Std_ReturnType NvM_SetRamBlockStatus(uint16 BlockId, boolean BlockChanged);

/**
 * @brief  同步缓存读：Cache 有效时直接返回，否则同步访问 MemIf 校验后回填。
 * @param  BlockId 块标识。
 * @param  DstPtr  目标缓冲区（长度按块配置）。
 * @return E_OK 表示读取且 CRC 校验成功。
 */
Std_ReturnType NvM_ReadBlockCached(uint16 BlockId, void *DstPtr);

/**
 * @brief  顺序写入一组块（按数组顺序执行，任一失败即停止后续块）。
 *         用于多块持久化：先写数据/事件块，最后写提交块。
 * @param  Entries 块列表。
 * @param  Count   数量（1..NVM_CFG_MAX_SET_BLOCKS）。
 * @param  Tag     0=普通块集，1=数据集写。
 * @return E_OK 表示已启动。
 */
Std_ReturnType NvM_WriteBlockSet(const NvM_WriteSetEntryType *Entries,
                                 uint8 Count, uint8 Tag);
/** @brief 查询最近一次块集合写入状态（NVM_REQ_*）。 */
Std_ReturnType NvM_GetBlockSetStatus(uint8 *ResultPtr);

/**
 * @brief  写入数据集（异步；先写数据块，最后写提交头块）。
 */
Std_ReturnType NvM_WriteDataset(uint16 DatasetId, const void *Data,
                                uint16 Length);
/** @brief 读取数据集（同步校验提交头、代次与 CRC）。 */
Std_ReturnType NvM_ReadDataset(uint16 DatasetId, void *Data,
                               uint16 Capacity, uint16 *LengthPtr);
/** @brief 查询数据集最近一次写状态。 */
Std_ReturnType NvM_GetDatasetStatus(uint16 DatasetId, uint8 *ResultPtr);

/** @brief 查询单块运行状态。 */
Std_ReturnType NvM_GetBlockStatus(uint16 BlockId,
                                  NvM_BlockStatusType *Status);
/** @brief 查询队列水位与块集合状态。 */
Std_ReturnType NvM_GetQueueInfo(NvM_QueueInfoType *Info);
/** @brief 读取统计。 */
Std_ReturnType NvM_GetStatistics(NvM_StatisticsType *Stats);
/** @brief 清零统计（不清队列水位上限）。 */
void NvM_ResetStatistics(void);

/**
 * @brief  读取版本信息。
 * @param  VersionInfo 输出缓冲区。
 */
void NvM_GetVersionInfo(Std_VersionInfoType *VersionInfo);

#ifdef __cplusplus
}
#endif

#endif /* NVM_H */
