/**
 * @file    Crypto.h
 * @brief   SmartCarOs 密码算法驱动（AES-128 / AES-CMAC / SHA-256 / CTR）。
 *
 * 纯软件可移植实现：不使用动态内存、不依赖操作系统，主机 gcc 可直接编译。
 * 密钥统一经 KeyM 获取；KeyM 未配置时退化为内建默认密钥，便于主机自检。
 */

#ifndef CRYPTO_H
#define CRYPTO_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief AES 分组长度（字节）。 */
#define CRYPTO_AES_BLOCK_LEN        ((uint32)16U)
/** @brief AES-128 密钥长度（字节）。 */
#define CRYPTO_AES_KEY_LEN          ((uint32)16U)
/** @brief AES-CMAC 输出长度（字节）。 */
#define CRYPTO_AES_CMAC_LEN         ((uint32)16U)
/** @brief SHA-256 摘要长度（字节）。 */
#define CRYPTO_SHA256_LEN           ((uint32)32U)

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define CRYPTO_API_INIT             ((uint8)0x00U)
#define CRYPTO_API_GET_VERSION_INFO ((uint8)0x01U)
#define CRYPTO_API_MAC_GENERATE     ((uint8)0x02U)
#define CRYPTO_API_MAC_VERIFY       ((uint8)0x03U)
#define CRYPTO_API_ENCRYPT          ((uint8)0x04U)
#define CRYPTO_API_DECRYPT          ((uint8)0x05U)
#define CRYPTO_API_HASH             ((uint8)0x06U)

/**
 * @brief  初始化密码驱动。
 *
 * 复位内部状态；密钥由 KeyM 管理，本函数不触碰密钥存储。
 */
void Crypto_Init(void);

/**
 * @brief  计算 AES-CMAC（RFC 4493）。
 * @param  keyId     密钥标识（转发给 KeyM_GetKey）。
 * @param  data      待认证数据，长度可为 0。
 * @param  length    数据长度（字节）。
 * @param  mac       输出缓冲，至少 CRYPTO_AES_CMAC_LEN 字节。
 * @param  macLength 输入为缓冲容量，输出为实际长度（16）。
 * @return E_OK 成功；E_NOT_OK 参数错误、未初始化或缓冲不足。
 */
Std_ReturnType Crypto_MacGenerate(uint32 keyId, const uint8 *data, uint32 length,
                                  uint8 *mac, uint32 *macLength);

/**
 * @brief  校验 AES-CMAC，允许按前缀截断比较（RFC 4493 截断规则）。
 * @param  keyId     密钥标识。
 * @param  data      待认证数据。
 * @param  length    数据长度（字节）。
 * @param  mac       待校验的 MAC。
 * @param  macLength MAC 长度，1..16；比较时使用计算值的前 macLength 字节。
 * @return E_OK 校验通过；E_NOT_OK 校验失败或参数错误。
 */
Std_ReturnType Crypto_MacVerify(uint32 keyId, const uint8 *data, uint32 length,
                                const uint8 *mac, uint32 macLength);

/**
 * @brief  AES-128 CTR 模式加密。
 * @param  keyId   密钥标识。
 * @param  plain   明文。
 * @param  length  字节数。
 * @param  cipher  密文输出，允许与 plain 指向同一缓冲（原地加密）。
 * @return E_OK 成功；E_NOT_OK 参数错误或未初始化。
 */
Std_ReturnType Crypto_Encrypt(uint32 keyId, const uint8 *plain, uint32 length,
                              uint8 *cipher);

/**
 * @brief  AES-128 CTR 模式解密（与加密同一变换）。
 * @param  keyId   密钥标识。
 * @param  cipher  密文。
 * @param  length  字节数。
 * @param  plain   明文输出，允许与 cipher 指向同一缓冲（原地解密）。
 * @return E_OK 成功；E_NOT_OK 参数错误或未初始化。
 */
Std_ReturnType Crypto_Decrypt(uint32 keyId, const uint8 *cipher, uint32 length,
                              uint8 *plain);

/**
 * @brief  计算 SHA-256 摘要。
 * @param  data         输入数据。
 * @param  length       数据长度（字节）。
 * @param  digest       输出缓冲，至少 CRYPTO_SHA256_LEN 字节。
 * @param  digestLength 输入为缓冲容量，输出为实际长度（32）。
 * @return E_OK 成功；E_NOT_OK 参数错误或缓冲不足。
 */
Std_ReturnType Crypto_Hash(const uint8 *data, uint32 length, uint8 *digest,
                           uint32 *digestLength);

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void Crypto_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* CRYPTO_H */
