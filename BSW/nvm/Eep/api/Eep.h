/**
 * @file    Eep.h
 * @brief   SmartCarOs EEPROM 驱动（Eep）接口。
 *
 * 以 2048 字节静态数组模拟外部 EEPROM。EEPROM 支持按字节改写，
 * 不需要先擦除；Eep 的读写擦均为同步完成，作业结果通过
 * Eep_GetStatus/Eep_GetJobResult 查询。
 */

#ifndef EEP_H
#define EEP_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 模拟 EEPROM 容量（字节，支持配置覆盖）。 */
#define EEP_TOTAL_SIZE          ((uint32)BSW_CFG_EEP_TOTAL_SIZE)
/** @brief 模拟 EEPROM 基地址。 */
#define EEP_BASE_ADDRESS        ((uint32)0x00000000U)

/** @brief 驱动未初始化。 */
#define EEP_UNINIT              ((uint8)0U)
/** @brief 驱动空闲。 */
#define EEP_IDLE                ((uint8)1U)
/** @brief 驱动忙。 */
#define EEP_BUSY                ((uint8)2U)

/** @brief 作业成功。 */
#define EEP_JOB_OK              ((uint8)0U)
/** @brief 作业排队或执行中。 */
#define EEP_JOB_PENDING         ((uint8)1U)
/** @brief 作业失败。 */
#define EEP_JOB_FAILED          ((uint8)2U)
/** @brief 作业被取消。 */
#define EEP_JOB_CANCELED        ((uint8)3U)

/** @brief EEPROM 驱动健康与访问统计。 */
typedef struct Eep_StatisticsType_tag {
    uint32 Reads;
    uint32 Writes;
    uint32 Erases;
    uint32 FailedOps;
    uint32 WriteProtectedRejects;
    uint32 EccErrors;
} Eep_StatisticsType;

/**
 * @brief  初始化 EEPROM 驱动。
 */
void Eep_Init(void);

/**
 * @brief  反初始化 EEPROM 驱动（不清除模拟内容）。
 */
void Eep_DeInit(void);

/**
 * @brief  从 EEPROM 读取数据。
 * @param  Address 起始地址。
 * @param  Data    目标缓冲区。
 * @param  Length  读取长度（字节）。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Eep_Read(uint32 Address, uint8 *Data, uint32 Length);

/**
 * @brief  向 EEPROM 写入数据。
 * @param  Address 起始地址。
 * @param  Data    源缓冲区。
 * @param  Length  写入长度（字节）。
 * @return E_OK 表示写入成功。
 */
Std_ReturnType Eep_Write(uint32 Address, const uint8 *Data, uint32 Length);

/**
 * @brief  擦除 EEPROM 区域（填充 0xFF）。
 * @param  Address 起始地址。
 * @param  Length  擦除长度（字节）。
 * @return E_OK 表示擦除成功。
 */
Std_ReturnType Eep_Erase(uint32 Address, uint32 Length);

/**
 * @brief  读取驱动状态。
 * @return EEP_UNINIT/EEP_IDLE/EEP_BUSY。
 */
uint8 Eep_GetStatus(void);

/**
 * @brief  读取最近一次作业结果。
 * @return EEP_JOB_*。
 */
uint8 Eep_GetJobResult(void);

/**
 * @brief  读取版本信息。
 * @param  VersionInfo 输出缓冲区。
 */
void Eep_GetVersionInfo(Std_VersionInfoType *VersionInfo);

/** @brief 目标 HAL 介质信息。 */
typedef struct Eep_HalInfoType_tag {
    uint32 TotalSize;
    uint8  EccSupported;
    uint8  WriteProtected;
    uint32 EccErrorCount;
    uint32 WriteCycleCount;
} Eep_HalInfoType;

/**
 * @brief  弱 HAL 钩子：查询目标 EEPROM 介质信息。
 * @return E_OK 表示查询成功。
 */
Std_ReturnType Eep_Hal_GetInfo(Eep_HalInfoType *Info);

/**
 * @brief  读取 EEPROM 统计。
 */
Std_ReturnType Eep_GetStatistics(Eep_StatisticsType *Stats);
/** @brief 清零 EEPROM 统计。 */
void Eep_ResetStatistics(void);

/**
 * @brief  弱 HAL 钩子：从 EEPROM 读取数据。
 * @param  Address 起始地址。
 * @param  Data    目标缓冲区。
 * @param  Length  读取长度。
 * @return E_OK 表示成功。
 */
Std_ReturnType Eep_Hal_Read(uint32 Address, uint8 *Data, uint32 Length);

/**
 * @brief  弱 HAL 钩子：向 EEPROM 写入数据。
 * @param  Address 起始地址。
 * @param  Data    源缓冲区。
 * @param  Length  写入长度。
 * @return E_OK 表示成功。
 */
Std_ReturnType Eep_Hal_Write(uint32 Address, const uint8 *Data, uint32 Length);

/**
 * @brief  弱 HAL 钩子：擦除 EEPROM 区域。
 * @param  Address 起始地址。
 * @param  Length  擦除长度。
 * @return E_OK 表示成功。
 */
Std_ReturnType Eep_Hal_Erase(uint32 Address, uint32 Length);

#ifdef __cplusplus
}
#endif

#endif /* EEP_H */
