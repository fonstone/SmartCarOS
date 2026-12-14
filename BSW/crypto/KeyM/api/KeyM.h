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

/** @brief 密钥状态：无效（未配置或校验失败）。 */
#define KEYM_STATUS_INVALID     ((uint8)0U)
/** @brief 密钥状态：有效（可参与运算）。 */
#define KEYM_STATUS_VALID       ((uint8)1U)

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define KEYM_API_INIT           ((uint8)0x00U)
#define KEYM_API_GET_VERSION_INFO ((uint8)0x01U)
#define KEYM_API_GET_KEY        ((uint8)0x02U)
#define KEYM_API_SET_KEY        ((uint8)0x03U)
#define KEYM_API_UPDATE_KEY     ((uint8)0x04U)
#define KEYM_API_GET_KEY_STATUS ((uint8)0x05U)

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
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void KeyM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* KEYM_H */
