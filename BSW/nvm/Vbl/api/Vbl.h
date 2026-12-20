/**
 * @file    Vbl.h
 * @brief   SmartCarOs 启动有效性与 OTA 接口（Vbl）。
 *
 * Vbl 在 16 KB 模拟 Flash 上维护应用区：
 *   - 0x0000 起为 256 字节应用头页，头部魔数 VBL_APP_MAGIC；
 *   - 0x0100 起为应用映像区，容量 15.75 KB。
 *
 * OTA 流程：擦除应用区 -> Vbl_StartUpdate(长度, 期望 CRC32) ->
 * 按 256 字节页顺序写入 -> Vbl_MainFunction 在整镜像 CRC32 匹配后
 * 写入含有效标志的应用头。任何非页对齐或乱序写入都会被拒绝。
 */

#ifndef VBL_H
#define VBL_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 应用有效魔数。 */
#define VBL_APP_MAGIC           ((uint32)0x5AA5C33CU)
/** @brief 页大小（字节）。 */
#define VBL_PAGE_SIZE           ((uint32)256U)
/** @brief 单个应用 bank 容量（字节）。 */
#define VBL_BANK_SIZE           ((uint32)16384U)
/** @brief bank 数量（A/B 双区）。 */
#define VBL_BANK_COUNT          ((uint8)2U)
/** @brief 模拟 Flash 总容量（字节，双 bank）。 */
#define VBL_FLASH_SIZE          ((uint32)(VBL_BANK_SIZE * VBL_BANK_COUNT))
/** @brief 应用区起始地址（也是头部魔数地址）。 */
#define VBL_APP_AREA_START      ((uint32)0x00000000U)
/** @brief 应用映像起始地址（头页之后）。 */
#define VBL_IMAGE_START         ((uint32)256U)
/** @brief 单个应用映像最大长度（字节）。 */
#define VBL_IMAGE_CAPACITY      (VBL_BANK_SIZE - VBL_IMAGE_START)
/** @brief 应用头有效长度（字节，头页其余部分填充 0xFF）。 */
#define VBL_HEADER_SIZE         ((uint32)32U)
/** @brief 签名长度（字节）。 */
#define VBL_SIGNATURE_SIZE      ((uint8)8U)
/** @brief 应用头版本。 */
#define VBL_HEADER_VERSION      ((uint8)1U)
/** @brief 有效标志值。 */
#define VBL_VALID_FLAG          ((uint8)0xA5U)
/** @brief 无效标志值。 */
#define VBL_INVALID_FLAG        ((uint8)0x00U)

/**
 * @brief  初始化 Vbl 并复位 OTA 会话。
 */
void Vbl_Init(void);

/**
 * @brief  校验应用是否有效（头部结构 + 整镜像 CRC32）。
 * @return TRUE 表示应用可启动。
 */
boolean Vbl_CheckAppValid(void);

/**
 * @brief  设置/清除应用有效标志。
 * @param  Valid TRUE 表示标记有效（要求镜像 CRC 匹配）。
 * @return E_OK 表示操作成功。
 */
Std_ReturnType Vbl_WriteAppValidFlag(boolean Valid);

/**
 * @brief  启动一次 OTA 升级会话（版本号自动递增，无签名要求）。
 * @param  ImageLength 镜像长度，必须为页大小的整数倍。
 * @param  ImageCrc32  镜像期望 CRC32。
 * @return E_OK 表示会话已建立。
 */
Std_ReturnType Vbl_StartUpdate(uint32 ImageLength, uint32 ImageCrc32);

/**
 * @brief  启动带版本与可选签名的 OTA 会话（写入非活动 bank）。
 * @param  ImageLength  镜像长度，页对齐。
 * @param  ImageCrc32   镜像期望 CRC32。
 * @param  ImageVersion 版本计数器，必须大于当前已提交版本与最小允许版本。
 * @param  Signature    期望的 8 字节签名；NULL 表示由调用方在无签名要求时省略。
 */
Std_ReturnType Vbl_StartUpdateEx(uint32 ImageLength, uint32 ImageCrc32,
                                 uint32 ImageVersion,
                                 const uint8 *Signature);

/**
 * @brief  断点续传：从非活动 bank 头页的挂起元数据与页位图恢复 OTA 会话。
 * @return E_OK 表示存在可恢复会话。
 */
Std_ReturnType Vbl_ResumeUpdate(void);

/**
 * @brief  查询当前 OTA 会话进度。
 */
Std_ReturnType Vbl_GetUpdateProgress(uint32 *Written, uint32 *Total);

/**
 * @brief  设置/查询签名校验开关（默认由 BSW_CFG_VBL_SIGNATURE_REQUIRED 决定）。
 */
void Vbl_SetSignatureRequired(boolean Required);
Std_ReturnType Vbl_GetSignatureRequired(boolean *Required);

/**
 * @brief  设置签名密钥（最多 16 字节，超长截断）；并计算镜像签名。
 */
Std_ReturnType Vbl_SetSignatureKey(const uint8 *Key, uint8 Length);
Std_ReturnType Vbl_CalculateSignature(const uint8 *Data, uint32 Length,
                                      uint8 *Signature);

/**
 * @brief  设置最小允许版本（防回滚下限）。
 */
Std_ReturnType Vbl_SetMinVersion(uint32 Version);
/** @brief 读取当前有效应用版本（升级计数器）。 */
Std_ReturnType Vbl_GetVersion(uint32 *Version);
/** @brief 读取当前有效应用所在 bank（0=A，1=B）。 */
Std_ReturnType Vbl_GetActiveBank(uint8 *Bank);
/**
 * @brief  回退到上一有效 bank：作废当前 bank 头并切换到另一个有效 bank。
 */
Std_ReturnType Vbl_Rollback(void);

/**
 * @brief  擦除应用区（按页对齐）。
 * @param  Address 起始地址，必须页对齐。
 * @param  Length  擦除长度，必须为页大小的整数倍。
 * @return E_OK 表示擦除成功。
 */
Std_ReturnType Vbl_MemoryMemDataErase(uint32 Address, uint32 Length);

/**
 * @brief  写入应用映像（按页对齐、顺序写入并累计 CRC32）。
 * @param  Address 起始地址，必须页对齐且等于当前写入游标。
 * @param  Data    源缓冲区。
 * @param  Length  写入长度，必须为页大小的整数倍。
 * @return E_OK 表示写入成功。
 */
Std_ReturnType Vbl_MemoryMemDataWrite(uint32 Address, const uint8 *Data,
                                      uint32 Length);

/**
 * @brief  读取应用区数据。
 * @param  Address 起始地址。
 * @param  Data    目标缓冲区。
 * @param  Length  读取长度。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Vbl_MemoryMemDataRead(uint32 Address, uint8 *Data,
                                     uint32 Length);

/**
 * @brief  OTA 主函数：整镜像 CRC 与签名校验通过后写入有效应用头并切换 bank。
 * @return E_OK 表示无错误；升级校验失败返回 E_NOT_OK。
 */
Std_ReturnType Vbl_MainFunction(void);

/**
 * @brief  读取版本信息。
 * @param  VersionInfo 输出缓冲区。
 */
void Vbl_GetVersionInfo(Std_VersionInfoType *VersionInfo);

/**
 * @brief  弱 HAL 钩子：擦除模拟 Flash。
 * @param  Address 起始地址，必须页对齐。
 * @param  Length  擦除长度，必须为页大小的整数倍。
 * @return E_OK 表示成功。
 */
Std_ReturnType Vbl_Hal_Erase(uint32 Address, uint32 Length);

/**
 * @brief  弱 HAL 钩子：写入模拟 Flash。
 * @param  Address 起始地址，必须页对齐。
 * @param  Data    源缓冲区。
 * @param  Length  写入长度，必须为页大小的整数倍。
 * @return E_OK 表示成功。
 */
Std_ReturnType Vbl_Hal_Write(uint32 Address, const uint8 *Data, uint32 Length);

/**
 * @brief  弱 HAL 钩子：读取模拟 Flash。
 * @param  Address 起始地址。
 * @param  Data    目标缓冲区。
 * @param  Length  读取长度。
 * @return E_OK 表示成功。
 */
Std_ReturnType Vbl_Hal_Read(uint32 Address, uint8 *Data, uint32 Length);

#ifdef __cplusplus
}
#endif

#endif /* VBL_H */
