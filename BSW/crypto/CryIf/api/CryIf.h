/**
 * @file    CryIf.h
 * @brief   SmartCarOs 密码接口层（Crypto Interface）。
 *
 * 位于 CSM 与密码驱动之间：按作业号（jobId）选择算法类别与默认密钥，
 * 再分发到具体驱动（当前为 Crypto 软件驱动）。
 */

#ifndef CRYIF_H
#define CRYIF_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 作业支持的算法类别：不限。 */
#define CRYIF_ALGO_ANY          ((uint8)0U)
/** @brief 作业支持的算法类别：MAC。 */
#define CRYIF_ALGO_MAC          ((uint8)1U)
/** @brief 作业支持的算法类别：对称加解密。 */
#define CRYIF_ALGO_CIPHER       ((uint8)2U)
/** @brief 作业支持的算法类别：哈希。 */
#define CRYIF_ALGO_HASH         ((uint8)3U)

/** @brief 使用作业配置中的默认密钥。 */
#define CRYIF_KEY_FROM_JOB      ((uint32)0xFFFFFFFFUL)

/** @brief 算法标识（数值与 Crypto 驱动算法表一致）。 */
#define CRYIF_ALG_AES_128_ECB   ((uint8)0U)
#define CRYIF_ALG_AES_128_CBC   ((uint8)1U)
#define CRYIF_ALG_AES_128_CTR   ((uint8)2U)
#define CRYIF_ALG_AES_CMAC_128  ((uint8)3U)
#define CRYIF_ALG_HMAC_SHA256   ((uint8)4U)
#define CRYIF_ALG_SHA256        ((uint8)5U)
#define CRYIF_ALG_CRC32         ((uint8)6U)
#define CRYIF_ALG_ANY           ((uint8)7U)

typedef uint8 CryIf_AlgIdType;

/** @brief 驱动函数表（由 CryIf 路由调用）。 */
typedef struct CryIf_DrvFuncType_tag {
    Std_ReturnType (*MacGenerate)(uint32 keySlot, uint8 algId,
                                  const uint8 *pData, uint32 Len,
                                  uint8 *pMac, uint32 *pMacLen);
    Std_ReturnType (*MacVerify)(uint32 keySlot, uint8 algId,
                                const uint8 *pData, uint32 Len,
                                const uint8 *pMac, uint32 MacLen);
    Std_ReturnType (*Encrypt)(uint32 keySlot, uint8 algId,
                              const uint8 *pIn, uint32 Len, uint8 *pOut);
    Std_ReturnType (*Decrypt)(uint32 keySlot, uint8 algId,
                              const uint8 *pIn, uint32 Len, uint8 *pOut);
    Std_ReturnType (*HashCalculate)(const uint8 *pData, uint32 Len,
                                    uint8 *pHash, uint32 *pHashLen);
    Std_ReturnType (*Crc32Calculate)(const uint8 *pData, uint32 Len,
                                     uint32 *pCrc);
    Std_ReturnType (*RandomGenerate)(uint8 *pBuf, uint32 Len);
} CryIf_DrvFuncType;

/** @brief 密钥-驱动映射项。 */
typedef struct CryIf_KeyMapType_tag {
    uint32         keyId;
    uint8          drvIdx;
    uint32         drvKeySlot;
    CryIf_AlgIdType algId;
} CryIf_KeyMapType;

/** @brief 作业状态。 */
typedef uint8 CryIf_JobStatusType;
#define CRYIF_JOB_IDLE          ((CryIf_JobStatusType)0U)
#define CRYIF_JOB_BUSY          ((CryIf_JobStatusType)1U)
#define CRYIF_JOB_OK            ((CryIf_JobStatusType)2U)
#define CRYIF_JOB_FAILED        ((CryIf_JobStatusType)3U)

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define CRYIF_API_INIT              ((uint8)0x00U)
#define CRYIF_API_GET_VERSION_INFO  ((uint8)0x01U)
#define CRYIF_API_MAC_GENERATE      ((uint8)0x02U)
#define CRYIF_API_MAC_VERIFY        ((uint8)0x03U)
#define CRYIF_API_ENCRYPT           ((uint8)0x04U)
#define CRYIF_API_DECRYPT           ((uint8)0x05U)
#define CRYIF_API_HASH              ((uint8)0x06U)
#define CRYIF_API_GET_JOB_STATUS    ((uint8)0x07U)
#define CRYIF_API_HASH_CALCULATE    ((uint8)0x08U)
#define CRYIF_API_CRC32             ((uint8)0x09U)
#define CRYIF_API_RANDOM_GENERATE   ((uint8)0x0AU)
#define CRYIF_API_REGISTER_DRIVER   ((uint8)0x0BU)
#define CRYIF_API_SET_KEY_ROUTE     ((uint8)0x0CU)
#define CRYIF_API_MAIN_FUNCTION     ((uint8)0x0DU)
#define CRYIF_API_ASYNC_MAC_GENERATE ((uint8)0x0EU)
#define CRYIF_API_ASYNC_MAC_VERIFY  ((uint8)0x0FU)
#define CRYIF_API_ASYNC_ENCRYPT     ((uint8)0x10U)
#define CRYIF_API_ASYNC_DECRYPT     ((uint8)0x11U)
#define CRYIF_API_ASYNC_HASH        ((uint8)0x12U)
#define CRYIF_API_GET_JOB_RESULT    ((uint8)0x13U)

/**
 * @brief  初始化密码接口层，复位所有作业状态。
 */
void CryIf_Init(void);

/**
 * @brief  生成 MAC。
 * @param  jobId     作业号，0..BSW_CFG_CSM_MAX_JOB-1。
 * @param  keyId     密钥标识；CRYIF_KEY_FROM_JOB 表示使用作业默认密钥。
 * @param  data      输入数据。
 * @param  length    数据长度（字节）。
 * @param  mac       输出 MAC 缓冲。
 * @param  macLength 输入为容量，输出为实际长度。
 * @return E_OK 成功；E_NOT_OK 作业未配置、算法类别不符或参数错误。
 */
Std_ReturnType CryIf_MacGenerate(uint32 jobId, uint32 keyId, const uint8 *data,
                                 uint32 length, uint8 *mac, uint32 *macLength);

/**
 * @brief  校验 MAC。
 * @param  jobId     作业号。
 * @param  keyId     密钥标识。
 * @param  data      输入数据。
 * @param  length    数据长度（字节）。
 * @param  mac       待校验 MAC。
 * @param  macLength MAC 长度。
 * @return E_OK 校验通过；E_NOT_OK 校验失败或作业不可用。
 */
Std_ReturnType CryIf_MacVerify(uint32 jobId, uint32 keyId, const uint8 *data,
                               uint32 length, const uint8 *mac,
                               uint32 macLength);

/**
 * @brief  对称加密。
 * @param  jobId  作业号。
 * @param  keyId  密钥标识。
 * @param  plain  明文。
 * @param  length 字节数。
 * @param  cipher 密文输出。
 * @return E_OK 成功；E_NOT_OK 作业不可用或参数错误。
 */
Std_ReturnType CryIf_Encrypt(uint32 jobId, uint32 keyId, const uint8 *plain,
                             uint32 length, uint8 *cipher);

/**
 * @brief  对称解密。
 * @param  jobId  作业号。
 * @param  keyId  密钥标识。
 * @param  cipher 密文。
 * @param  length 字节数。
 * @param  plain  明文输出。
 * @return E_OK 成功；E_NOT_OK 作业不可用或参数错误。
 */
Std_ReturnType CryIf_Decrypt(uint32 jobId, uint32 keyId, const uint8 *cipher,
                             uint32 length, uint8 *plain);

/**
 * @brief  计算哈希摘要。
 * @param  jobId        作业号。
 * @param  keyId        密钥标识（哈希作业未使用，保留接口一致性）。
 * @param  data         输入数据。
 * @param  length       数据长度（字节）。
 * @param  digest       摘要输出。
 * @param  digestLength 输入为容量，输出为实际长度。
 * @return E_OK 成功；E_NOT_OK 作业不可用或参数错误。
 */
Std_ReturnType CryIf_Hash(uint32 jobId, uint32 keyId, const uint8 *data,
                          uint32 length, uint8 *digest, uint32 *digestLength);

/**
 * @brief  查询作业状态。
 * @param  jobId 作业号。
 * @return CRYIF_JOB_* 状态值；非法作业号返回 CRYIF_JOB_IDLE。
 */
CryIf_JobStatusType CryIf_GetJobStatus(uint32 jobId);

/*==============================================================================
 * 扩展接口（算法分派 / 多驱动 / 密钥映射 / 异步作业）
 *============================================================================*/

/** @brief 注册/替换指定驱动索引的函数表（静态存储，无动态内存）。 */
Std_ReturnType CryIf_RegisterDriver(uint8 drvIdx,
                                    const CryIf_DrvFuncType *pDrvFuncs);

/** @brief 配置密钥路由（keyId -> 驱动/驱动密钥槽/算法）。 */
Std_ReturnType CryIf_SetKeyRoute(uint32 keyId, uint8 drvIdx,
                                 uint32 drvKeySlot, CryIf_AlgIdType algId);

/** @brief 按指定算法生成 MAC（algId=ANY 时采用密钥映射/默认算法）。 */
Std_ReturnType CryIf_MacGenerateAlg(uint32 jobId, uint32 keyId,
                                    CryIf_AlgIdType algId, const uint8 *data,
                                    uint32 length, uint8 *mac,
                                    uint32 *macLength);

/** @brief 按指定算法校验 MAC。 */
Std_ReturnType CryIf_MacVerifyAlg(uint32 jobId, uint32 keyId,
                                  CryIf_AlgIdType algId, const uint8 *data,
                                  uint32 length, const uint8 *mac,
                                  uint32 macLength);

/** @brief 按指定算法对称加密。 */
Std_ReturnType CryIf_EncryptAlg(uint32 jobId, uint32 keyId,
                                CryIf_AlgIdType algId, const uint8 *plain,
                                uint32 length, uint8 *cipher);

/** @brief 按指定算法对称解密。 */
Std_ReturnType CryIf_DecryptAlg(uint32 jobId, uint32 keyId,
                                CryIf_AlgIdType algId, const uint8 *cipher,
                                uint32 length, uint8 *plain);

/** @brief 无作业哈希计算（SHA-256，输出 32 字节）。 */
Std_ReturnType CryIf_HashCalculate(const uint8 *data, uint32 length,
                                   uint8 *digest);

/** @brief CRC32 计算。 */
Std_ReturnType CryIf_Crc32(const uint8 *data, uint32 length, uint32 *crc);

/** @brief 随机数生成。 */
Std_ReturnType CryIf_RandomGenerate(uint8 *buf, uint32 length);

/** @brief 提交异步 MAC 生成作业（输出 16 字节 CMAC）。 */
Std_ReturnType CryIf_AsyncMacGenerate(uint32 jobId, uint32 keyId,
                                      const uint8 *data, uint32 length,
                                      uint8 *mac);

/** @brief 提交异步 MAC 生成作业（显式算法与长度）。 */
Std_ReturnType CryIf_AsyncMacGenerateEx(uint32 jobId, uint32 keyId,
                                        CryIf_AlgIdType algId,
                                        const uint8 *data, uint32 length,
                                        uint8 *mac, uint32 *macLength);

/** @brief 提交异步 MAC 校验作业。 */
Std_ReturnType CryIf_AsyncMacVerify(uint32 jobId, uint32 keyId,
                                    CryIf_AlgIdType algId, const uint8 *data,
                                    uint32 length, const uint8 *mac,
                                    uint32 macLength);

/** @brief 提交异步加密作业。 */
Std_ReturnType CryIf_AsyncEncrypt(uint32 jobId, uint32 keyId,
                                  CryIf_AlgIdType algId, const uint8 *plain,
                                  uint32 length, uint8 *cipher);

/** @brief 提交异步解密作业。 */
Std_ReturnType CryIf_AsyncDecrypt(uint32 jobId, uint32 keyId,
                                  CryIf_AlgIdType algId, const uint8 *cipher,
                                  uint32 length, uint8 *plain);

/** @brief 提交异步哈希作业。 */
Std_ReturnType CryIf_AsyncHash(uint32 jobId, uint32 keyId,
                               const uint8 *data, uint32 length, uint8 *digest,
                               uint32 *digestLength);

/** @brief 异步作业主函数：每次推进一条队列作业。 */
void CryIf_MainFunction(void);

/** @brief 读取异步/同步作业结果：仅 CRYIF_JOB_OK 返回 E_OK。 */
Std_ReturnType CryIf_GetJobResult(uint32 jobId);

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void CryIf_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* CRYIF_H */
