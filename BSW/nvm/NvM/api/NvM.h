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

/** @brief 默认块配置表。 */
extern const NvM_BlockDescriptorType NvM_BlockConfig[];
/** @brief 默认块配置数量。 */
extern const uint16 NvM_BlockConfigCount;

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
 * @brief  读取版本信息。
 * @param  VersionInfo 输出缓冲区。
 */
void NvM_GetVersionInfo(Std_VersionInfoType *VersionInfo);

#ifdef __cplusplus
}
#endif

#endif /* NVM_H */
