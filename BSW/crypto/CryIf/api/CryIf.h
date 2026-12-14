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

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void CryIf_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* CRYIF_H */
