/**
 * @file    Csm.h
 * @brief   SmartCarOs 密码服务管理器（Crypto Service Manager）。
 *
 * 提供密码作业的同步执行与作业队列：调用者以作业号提交请求，CSM 立即
 * 通过 CryIf 执行；若同一作业正在执行，则请求进入静态队列，由
 * Csm_MainFunction 在后续周期补执行。
 */

#ifndef CSM_H
#define CSM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 作业状态：空闲。 */
#define CSM_JOB_IDLE        ((uint8)0U)
/** @brief 作业状态：已排队，等待主函数执行。 */
#define CSM_JOB_PENDING     ((uint8)1U)
/** @brief 作业状态：正在执行。 */
#define CSM_JOB_BUSY        ((uint8)2U)
/** @brief 作业状态：最近一次执行成功。 */
#define CSM_JOB_OK          ((uint8)3U)
/** @brief 作业状态：最近一次执行失败。 */
#define CSM_JOB_FAILED      ((uint8)4U)

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define CSM_API_INIT                ((uint8)0x00U)
#define CSM_API_GET_VERSION_INFO    ((uint8)0x01U)
#define CSM_API_MAIN_FUNCTION       ((uint8)0x02U)
#define CSM_API_MAC_GENERATE        ((uint8)0x03U)
#define CSM_API_MAC_VERIFY          ((uint8)0x04U)
#define CSM_API_ENCRYPT             ((uint8)0x05U)
#define CSM_API_DECRYPT             ((uint8)0x06U)
#define CSM_API_HASH                ((uint8)0x07U)
#define CSM_API_GET_JOB_STATUS      ((uint8)0x08U)

/**
 * @brief  初始化密码服务管理器，清空作业队列与状态。
 */
void Csm_Init(void);

/**
 * @brief  周期主函数：执行排队中的密码作业。
 */
void Csm_MainFunction(void);

/**
 * @brief  提交 MAC 生成作业（同步执行）。
 * @param  jobId     作业号，0..BSW_CFG_CSM_MAX_JOB-1。
 * @param  keyId     密钥标识（0xFFFFFFFF 使用作业默认密钥）。
 * @param  data      输入数据。
 * @param  length    数据长度（字节）。
 * @param  mac       输出 MAC 缓冲。
 * @param  macLength 输入为容量，输出为实际长度。
 * @return E_OK 已执行成功或已入队；E_NOT_OK 参数错误、队列满或执行失败。
 */
Std_ReturnType Csm_MacGenerate(uint32 jobId, uint32 keyId, const uint8 *data,
                               uint32 length, uint8 *mac, uint32 *macLength);

/**
 * @brief  提交 MAC 校验作业（同步执行）。
 * @param  jobId     作业号。
 * @param  keyId     密钥标识。
 * @param  data      输入数据。
 * @param  length    数据长度。
 * @param  mac       待校验 MAC。
 * @param  macLength MAC 长度。
 * @return E_OK 校验通过；E_NOT_OK 校验失败或作业不可用。
 */
Std_ReturnType Csm_MacVerify(uint32 jobId, uint32 keyId, const uint8 *data,
                             uint32 length, const uint8 *mac, uint32 macLength);

/**
 * @brief  提交加密作业（同步执行）。
 * @param  jobId  作业号。
 * @param  keyId  密钥标识。
 * @param  plain  明文。
 * @param  length 字节数。
 * @param  cipher 密文输出。
 * @return E_OK 成功；E_NOT_OK 作业不可用或参数错误。
 */
Std_ReturnType Csm_Encrypt(uint32 jobId, uint32 keyId, const uint8 *plain,
                           uint32 length, uint8 *cipher);

/**
 * @brief  提交解密作业（同步执行）。
 * @param  jobId  作业号。
 * @param  keyId  密钥标识。
 * @param  cipher 密文。
 * @param  length 字节数。
 * @param  plain  明文输出。
 * @return E_OK 成功；E_NOT_OK 作业不可用或参数错误。
 */
Std_ReturnType Csm_Decrypt(uint32 jobId, uint32 keyId, const uint8 *cipher,
                           uint32 length, uint8 *plain);

/**
 * @brief  提交哈希作业（同步执行）。
 * @param  jobId        作业号。
 * @param  keyId        密钥标识（哈希未使用）。
 * @param  data         输入数据。
 * @param  length       数据长度。
 * @param  digest       摘要输出。
 * @param  digestLength 输入为容量，输出为实际长度。
 * @return E_OK 成功；E_NOT_OK 作业不可用或参数错误。
 */
Std_ReturnType Csm_Hash(uint32 jobId, uint32 keyId, const uint8 *data,
                        uint32 length, uint8 *digest, uint32 *digestLength);

/**
 * @brief  查询作业状态。
 * @param  jobId 作业号。
 * @return CSM_JOB_* 状态值；非法作业号返回 CSM_JOB_IDLE。
 */
uint8 Csm_GetJobStatus(uint32 jobId);

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void Csm_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* CSM_H */
