/**
 * @file    KeyM.h
 * @brief   SmartCarOs 密钥管理（Key Manager）。
 *
 * 提供 8 个 AES-128 密钥槽的配置、读取与状态查询。密钥以静态数组保存，
 * 不进行动态分配；每个槽附带 8 位校验和，用于检测存储区损坏。
 */

#ifndef KEYM_H
#define KEYM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 单把密钥的最大长度（字节）。 */
#define KEYM_KEY_LEN            ((uint32)16U)
/** @brief 密钥槽数量。 */
#define KEYM_NUM_KEYS           ((uint32)BSW_CFG_KEYM_MAX_KEY)
/** @brief 单把密钥的 NV 块大小（头部 16 + 密文 16 + CMAC 标签 16）。 */
#define KEYM_NV_BLOCK_SIZE      ((uint16)48U)
/** @brief 逻辑 NV 块起始编号（每密钥占 2 个块：两个代次）。 */
#define KEYM_NVM_BLOCK_BASE     ((uint16)0x40U)

/** @brief 密钥状态：无效（未配置或校验失败）。 */
#define KEYM_STATUS_INVALID     ((uint8)0U)
/** @brief 密钥状态：有效（可参与运算）。 */
#define KEYM_STATUS_VALID       ((uint8)1U)

/** @brief 密钥类型。 */
typedef uint8 KeyM_KeyType;
#define KEYM_KEY_TYPE_SYMMETRIC ((KeyM_KeyType)0U)
#define KEYM_KEY_TYPE_MAC       ((KeyM_KeyType)1U)
#define KEYM_KEY_TYPE_ROOT      ((KeyM_KeyType)2U)
#define KEYM_KEY_TYPE_SESSION   ((KeyM_KeyType)3U)

/** @brief 密钥静态配置。 */
typedef struct KeyM_KeyConfigType_tag {
    uint32       keyId;        /**< 全局密钥 ID。 */
    KeyM_KeyType keyType;      /**< 密钥类型。 */
    uint8        keyLen;       /**< 密钥长度（字节）。 */
    uint8        accessMask;   /**< 访问权限掩码（服务位图）。 */
    uint16       nvmBlockId;   /**< NV 块基址（占连续 2 块）。 */
    uint8        ramSlotIdx;   /**< RAM 密钥槽索引。 */
    boolean      writeOnce;    /**< 一次性写入后不可修改。 */
} KeyM_KeyConfigType;

/** @brief 密钥管理运行统计。 */
typedef struct KeyM_StatisticsType_tag {
    uint32 Loads;
    uint32 Unloads;
    uint32 Updates;
    uint32 Derives;
    uint32 Erases;
    uint32 AccessDenied;
    uint32 StorageFailures;
    uint32 VerifyFailures;
} KeyM_StatisticsType;

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define KEYM_API_INIT             ((uint8)0x00U)
#define KEYM_API_GET_VERSION_INFO ((uint8)0x01U)
#define KEYM_API_GET_KEY          ((uint8)0x02U)
#define KEYM_API_SET_KEY          ((uint8)0x03U)
#define KEYM_API_UPDATE_KEY       ((uint8)0x04U)
#define KEYM_API_GET_KEY_STATUS   ((uint8)0x05U)
#define KEYM_API_LOAD_KEY         ((uint8)0x06U)
#define KEYM_API_UNLOAD_KEY       ((uint8)0x07U)
#define KEYM_API_REPLACE_KEY      ((uint8)0x08U)
#define KEYM_API_DERIVE_KEY       ((uint8)0x09U)
#define KEYM_API_ERASE_KEY        ((uint8)0x0AU)
#define KEYM_API_MAIN_FUNCTION    ((uint8)0x0BU)
#define KEYM_API_GET_CONFIG       ((uint8)0x0CU)
#define KEYM_API_FORMAT_STORAGE   ((uint8)0x0DU)
#define KEYM_API_GET_STATISTICS   ((uint8)0x0EU)

/**
 * @brief  初始化密钥管理。
 *
 * 所有密钥槽复位为无效状态，等待 KeyM_SetKey 配置。
 */
void KeyM_Init(void);

/**
 * @brief  读取密钥。
 * @param  keyId     密钥标识，0..KEYM_NUM_KEYS-1。
 * @param  key       输出缓冲，至少 KEYM_KEY_LEN 字节。
 * @param  keyLength 输入为缓冲容量，输出为实际密钥长度。
 * @return E_OK 成功；E_NOT_OK 密钥无效、未初始化或参数错误。
 */
Std_ReturnType KeyM_GetKey(uint32 keyId, uint8 *key, uint32 *keyLength);

/**
 * @brief  写入/配置密钥。
 * @param  keyId     密钥标识。
 * @param  key       密钥数据。
 * @param  keyLength 密钥长度，必须等于 KEYM_KEY_LEN。
 * @return E_OK 成功；E_NOT_OK 参数错误或密钥槽越界。
 */
Std_ReturnType KeyM_SetKey(uint32 keyId, const uint8 *key, uint32 keyLength);

/**
 * @brief  校验并刷新密钥状态（重算校验和，损坏时置为无效）。
 * @param  keyId 密钥标识。
 * @return E_OK 密钥完好且有效；E_NOT_OK 密钥未配置或校验失败。
 */
Std_ReturnType KeyM_UpdateKey(uint32 keyId);

/**
 * @brief  查询密钥状态。
 * @param  keyId  密钥标识。
 * @param  status 输出 KEYM_STATUS_INVALID / KEYM_STATUS_VALID。
 * @return E_OK 查询成功；E_NOT_OK 参数错误。
 */
Std_ReturnType KeyM_GetKeyStatus(uint32 keyId, uint8 *status);

/**
 * @brief  读取密钥静态配置。
 */
Std_ReturnType KeyM_GetKeyConfig(uint32 keyId, KeyM_KeyConfigType *pConfig);

/**
 * @brief  按访问权限从加密 NV 存储加载密钥到 RAM 槽。
 * @param  keyId              密钥标识。
 * @param  requesterServiceId 请求服务号（0..7），按 accessMask 位校验。
 */
Std_ReturnType KeyM_LoadKey(uint32 keyId, uint8 requesterServiceId);

/**
 * @brief  卸载密钥：清零并释放 RAM 密钥槽（保留 NV 密文）。
 */
Std_ReturnType KeyM_UnloadKey(uint32 keyId);

/**
 * @brief  原子替换密钥：写非活动代次块、回读校验，成功后才更新 RAM 槽。
 */
Std_ReturnType KeyM_ReplaceKey(uint32 keyId, const uint8 *pNewKey,
                               uint32 keyLength);

/**
 * @brief  从根密钥派生工作密钥：derived = CMAC(rootKey, seed)，写入派生槽。
 */
Std_ReturnType KeyM_DeriveKey(uint32 rootKeyId, uint32 derivedKeyId,
                              const uint8 *pSeed, uint8 seedLength);

/**
 * @brief  安全擦除密钥：随机覆盖 NV 块并清零 RAM 槽。
 */
Std_ReturnType KeyM_EraseKey(uint32 keyId);

/**
 * @brief  KeyM 周期主函数。
 */
void KeyM_MainFunction(void);

/**
 * @brief  清空模拟 NV 存储并复位所有 RAM 槽（测试/出厂复位）。
 */
void KeyM_FormatStorage(void);

/**
 * @brief  读取运行统计。
 */
Std_ReturnType KeyM_GetStatistics(KeyM_StatisticsType *pStatistics);

/**
 * @brief  NV 块读 HAL（弱符号，默认使用静态模拟存储）。
 */
Std_ReturnType KeyM_Hal_ReadBlock(uint16 blockId, uint8 *pData,
                                  uint16 length);

/**
 * @brief  NV 块写 HAL（弱符号，默认使用静态模拟存储）。
 */
Std_ReturnType KeyM_Hal_WriteBlock(uint16 blockId, const uint8 *pData,
                                   uint16 length);

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void KeyM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* KEYM_H */
