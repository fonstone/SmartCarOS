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
/** @brief HMAC-SHA256 摘要长度（字节）。 */
#define CRYPTO_HMAC_SHA256_LEN      ((uint32)32U)
/** @brief CRC32 输出长度（字节）。 */
#define CRYPTO_CRC32_LEN            ((uint32)4U)

/** @brief 算法标识（与 CryIf 算法表数值一致）。 */
#define CRYPTO_ALG_AES_128_ECB      ((uint8)0U)
#define CRYPTO_ALG_AES_128_CBC      ((uint8)1U)
#define CRYPTO_ALG_AES_128_CTR      ((uint8)2U)
#define CRYPTO_ALG_AES_CMAC_128     ((uint8)3U)
#define CRYPTO_ALG_HMAC_SHA256      ((uint8)4U)
#define CRYPTO_ALG_SHA256           ((uint8)5U)
#define CRYPTO_ALG_CRC32            ((uint8)6U)
#define CRYPTO_ALG_ANY              ((uint8)7U)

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
#define CRYPTO_API_HMAC_SHA256      ((uint8)0x07U)
#define CRYPTO_API_CRC32            ((uint8)0x08U)
#define CRYPTO_API_RANDOM_GENERATE  ((uint8)0x09U)
#define CRYPTO_API_AES_ECB          ((uint8)0x0AU)
#define CRYPTO_API_AES_CBC          ((uint8)0x0BU)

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
 * @brief  按算法标识生成 MAC。
 *
 * algId 为 CRYPTO_ALG_ANY 或 CRYPTO_ALG_AES_CMAC_128 时执行 AES-CMAC（16 字节）；
 * 为 CRYPTO_ALG_HMAC_SHA256 时执行 HMAC-SHA256（32 字节）。
 */
Std_ReturnType Crypto_MacGenerateAlg(uint32 keyId, uint8 algId, const uint8 *data,
                                     uint32 length, uint8 *mac,
                                     uint32 *macLength);

/**
 * @brief  按算法标识校验 MAC（允许按前缀截断比较）。
 */
Std_ReturnType Crypto_MacVerifyAlg(uint32 keyId, uint8 algId, const uint8 *data,
                                   uint32 length, const uint8 *mac,
                                   uint32 macLength);

/**
 * @brief  按算法标识执行对称加密（CTR/ECB/CBC）。
 */
Std_ReturnType Crypto_EncryptAlg(uint32 keyId, uint8 algId, const uint8 *plain,
                                 uint32 length, uint8 *cipher);

/**
 * @brief  按算法标识执行对称解密（CTR/ECB/CBC）。
 */
Std_ReturnType Crypto_DecryptAlg(uint32 keyId, uint8 algId, const uint8 *cipher,
                                 uint32 length, uint8 *plain);

/**
 * @brief  AES-128 ECB 加密（长度必须为 16 的倍数）。
 */
Std_ReturnType Crypto_AesEcbEncrypt(uint32 keyId, const uint8 *plain,
                                    uint32 length, uint8 *cipher);

/**
 * @brief  AES-128 ECB 解密（长度必须为 16 的倍数）。
 */
Std_ReturnType Crypto_AesEcbDecrypt(uint32 keyId, const uint8 *cipher,
                                    uint32 length, uint8 *plain);

/**
 * @brief  AES-128 CBC 加密（显式 IV，长度必须为 16 的倍数）。
 */
Std_ReturnType Crypto_AesCbcEncrypt(uint32 keyId, const uint8 *iv,
                                    const uint8 *plain, uint32 length,
                                    uint8 *cipher);

/**
 * @brief  AES-128 CBC 解密（显式 IV，长度必须为 16 的倍数）。
 */
Std_ReturnType Crypto_AesCbcDecrypt(uint32 keyId, const uint8 *iv,
                                    const uint8 *cipher, uint32 length,
                                    uint8 *plain);

/**
 * @brief  计算 HMAC-SHA256（输出 32 字节）。
 */
Std_ReturnType Crypto_HmacSha256(uint32 keyId, const uint8 *data, uint32 length,
                                 uint8 *mac, uint32 *macLength);

/**
 * @brief  计算 CRC-32/ISO-HDLC（poly 0xEDB88320、init/xorout 0xFFFFFFFF）。
 */
Std_ReturnType Crypto_Crc32(const uint8 *data, uint32 length, uint32 *crc);

/**
 * @brief  生成随机字节（静态 xorshift64*，可选弱熵源混合）。
 */
Std_ReturnType Crypto_RandomGenerate(uint8 *buf, uint32 length);

/**
 * @brief  原始 AES-128 单分组加密（无 KeyM 依赖，供 KeyM 封装使用）。
 */
void Crypto_Aes128EncryptBlockRaw(const uint8 *key, const uint8 *in,
                                  uint8 *out);

/**
 * @brief  原始 AES-128 单分组解密（无 KeyM 依赖，供 KeyM 封装使用）。
 */
void Crypto_Aes128DecryptBlockRaw(const uint8 *key, const uint8 *in,
                                  uint8 *out);

/**
 * @brief  原始 AES-CMAC（无 KeyM 依赖，供 KeyM 派生使用）。
 */
void Crypto_Aes128CmacRaw(const uint8 *key, const uint8 *data, uint32 length,
                          uint8 *mac);

/**
 * @brief  目标板随机熵源钩子（弱符号），返回 TRUE 表示已填充缓冲区。
 */
boolean Crypto_Hal_GetEntropy(uint8 *buf, uint32 length);

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void Crypto_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* CRYPTO_H */
