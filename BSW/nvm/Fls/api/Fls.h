/**
 * @file    Fls.h
 * @brief   SmartCarOs Flash 驱动（Fls）接口。
 *
 * 以 2 个 4096 字节扇区模拟片上 Flash。编程遵循 1->0 规则，
 * 擦除按扇区进行并把目标区域恢复为 0xFF。驱动采用单作业异步模型：
 * Fls_Read/Fls_Write/Fls_Erase 只登记作业，Fls_MainFunction 推进作业，
 * 上层通过 Fls_GetStatus/Fls_GetJobResult 查询执行结果。
 *
 * 约束：写入源缓冲区必须保持有效，直到作业完成（AUTOSAR Fls 语义）。
 */

#ifndef FLS_H
#define FLS_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 单个扇区大小（字节，支持配置覆盖）。 */
#define FLS_SECTOR_SIZE         ((uint32)BSW_CFG_FLS_SECTOR_SIZE)
/** @brief 扇区数量。 */
#define FLS_SECTOR_COUNT        ((uint32)2U)
/** @brief 模拟 Flash 总容量（字节）。 */
#define FLS_TOTAL_SIZE          (FLS_SECTOR_SIZE * FLS_SECTOR_COUNT)
/** @brief 模拟 Flash 基地址。 */
#define FLS_BASE_ADDRESS        ((uint32)0x00000000U)

/** @brief 驱动未初始化。 */
#define FLS_UNINIT              ((uint8)0U)
/** @brief 驱动空闲，可接受新作业。 */
#define FLS_IDLE                ((uint8)1U)
/** @brief 驱动忙，作业执行中。 */
#define FLS_BUSY                ((uint8)2U)

/** @brief 作业成功。 */
#define FLS_JOB_OK              ((uint8)0U)
/** @brief 作业排队或执行中。 */
#define FLS_JOB_PENDING         ((uint8)1U)
/** @brief 作业失败。 */
#define FLS_JOB_FAILED          ((uint8)2U)
/** @brief 作业被取消。 */
#define FLS_JOB_CANCELED        ((uint8)3U)

/** @brief Flash 驱动健康与访问统计。 */
typedef struct Fls_StatisticsType_tag {
    uint32 ReadJobs;
    uint32 WriteJobs;
    uint32 EraseJobs;
    uint32 FailedJobs;
    uint32 EccErrors;
    uint32 BusyRejects;
    uint32 PowerLossEvents;
} Fls_StatisticsType;

/**
 * @brief  初始化 Flash 驱动。
 */
void Fls_Init(void);

/**
 * @brief  反初始化 Flash 驱动（不清除模拟内容）。
 */
void Fls_DeInit(void);

/**
 * @brief  登记 Flash 读作业。
 * @param  Address 起始地址。
 * @param  Data    目标缓冲区。
 * @param  Length  读取长度（字节）。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType Fls_Read(uint32 Address, uint8 *Data, uint32 Length);

/**
 * @brief  登记 Flash 写作业。
 * @param  Address 起始地址。
 * @param  Data    源缓冲区，作业完成前必须保持有效。
 * @param  Length  写入长度（字节）。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType Fls_Write(uint32 Address, const uint8 *Data, uint32 Length);

/**
 * @brief  登记 Flash 擦除作业。
 * @param  Address 起始地址，必须扇区对齐。
 * @param  Length  擦除长度，必须为扇区大小的整数倍。
 * @return E_OK 表示作业已登记。
 */
Std_ReturnType Fls_Erase(uint32 Address, uint32 Length);

/**
 * @brief  读取驱动状态。
 * @return FLS_UNINIT/FLS_IDLE/FLS_BUSY。
 */
uint8 Fls_GetStatus(void);

/**
 * @brief  读取最近一次作业结果。
 * @return FLS_JOB_*。
 */
uint8 Fls_GetJobResult(void);

/**
 * @brief  驱动主函数，推进当前作业。
 */
void Fls_MainFunction(void);

/**
 * @brief  读取驱动统计。
 * @param  Stats 输出统计。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Fls_GetStatistics(Fls_StatisticsType *Stats);

/**
 * @brief  清零驱动统计。
 */
void Fls_ResetStatistics(void);

/**
 * @brief  读取版本信息。
 * @param  VersionInfo 输出缓冲区。
 */
void Fls_GetVersionInfo(Std_VersionInfoType *VersionInfo);

/**
 * @brief  弱 HAL 钩子：从存储介质读取数据。
 * @param  Address 起始地址。
 * @param  Data    目标缓冲区。
 * @param  Length  读取长度。
 * @return E_OK 表示成功。
 */
Std_ReturnType Fls_Hal_Read(uint32 Address, uint8 *Data, uint32 Length);

/**
 * @brief  弱 HAL 钩子：向存储介质编程数据。
 * @param  Address 起始地址。
 * @param  Data    源缓冲区。
 * @param  Length  写入长度。
 * @return E_OK 表示成功。
 */
Std_ReturnType Fls_Hal_Write(uint32 Address, const uint8 *Data, uint32 Length);

/** @brief 目标 HAL 介质信息与健康状态（弱符号可覆盖）。 */
typedef struct Fls_HalInfoType_tag {
    uint32 SectorSize;
    uint32 SectorCount;
    uint8  EccSupported;
    uint8  PowerLossSafe;
    uint32 EccErrorCount;
} Fls_HalInfoType;

/**
 * @brief  弱 HAL 钩子：查询目标 Flash 介质信息。
 * @return E_OK 表示查询成功。
 */
Std_ReturnType Fls_Hal_GetInfo(Fls_HalInfoType *Info);

/**
 * @brief  弱 HAL 钩子：擦除存储介质。
 * @param  Address 起始地址，必须扇区对齐。
 * @param  Length  擦除长度，必须为扇区大小的整数倍。
 * @return E_OK 表示成功。
 */
Std_ReturnType Fls_Hal_Erase(uint32 Address, uint32 Length);

#ifdef __cplusplus
}
#endif

#endif /* FLS_H */
