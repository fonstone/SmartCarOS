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
#include "CryIf.h"

#ifdef __cplusplus
extern "C" {
#endif

/*==============================================================================
 * 服务配置（AUTOSAR CSM Service 抽象）
 *============================================================================*/
typedef uint8 Csm_ServiceIdType;
#define CSM_SERVICE_SECOC_CMAC      ((Csm_ServiceIdType)0U)
#define CSM_SERVICE_E2E_CRC         ((Csm_ServiceIdType)1U)
#define CSM_SERVICE_OTA_AES_CBC     ((Csm_ServiceIdType)2U)
#define CSM_SERVICE_DIAG_SECURITY   ((Csm_ServiceIdType)3U)
#define CSM_SERVICE_MAX_NUM         ((uint8)BSW_CFG_CSM_MAX_SERVICE)

/** @brief 服务配置项。 */
typedef struct Csm_ServiceConfigType_tag {
    Csm_ServiceIdType serviceId;     /**< 服务 ID。 */
    uint32            keyId;         /**< 关联密钥 ID。 */
    uint8             jobId;         /**< 关联 CryIf 作业号。 */
    CryIf_AlgIdType   algId;         /**< 关联算法。 */
    uint8             macLen;        /**< MAC/摘要输出长度（字节）。 */
    uint8             keyLen;        /**< 密钥长度（字节）。 */
    boolean           accessAllowed; /**< 访问权限控制。 */
} Csm_ServiceConfigType;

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
#define CSM_API_GENERATE_MAC        ((uint8)0x09U)
#define CSM_API_VERIFY_MAC          ((uint8)0x0AU)
#define CSM_API_ENCRYPT_DATA        ((uint8)0x0BU)
#define CSM_API_DECRYPT_DATA        ((uint8)0x0CU)
#define CSM_API_CALCULATE_HASH      ((uint8)0x0DU)
#define CSM_API_SECOC_GENERATE_MAC  ((uint8)0x0EU)
#define CSM_API_CRC32               ((uint8)0x0FU)
#define CSM_API_GET_SERVICE_CONFIG  ((uint8)0x10U)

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

/*==============================================================================
 * 服务级 API（按 ServiceId 封装密钥/算法/权限）
 *============================================================================*/

/**
 * @brief  按服务配置生成 MAC（输出 service.macLen 字节，必要时截断）。
 */
Std_ReturnType Csm_GenerateMac(Csm_ServiceIdType ServiceId,
                               const uint8 *pData, uint32 Len, uint8 *pMac);

/**
 * @brief  按服务配置校验 MAC；pResult 输出 TRUE/FALSE。
 * @return E_OK 表示校验计算完成（结果见 pResult）；E_NOT_OK 参数/服务/计算错误。
 */
Std_ReturnType Csm_VerifyMac(Csm_ServiceIdType ServiceId,
                             const uint8 *pData, uint32 Len,
                             const uint8 *pMac, boolean *pResult);

/**
 * @brief  按服务配置加密数据（如 OTA AES-CBC）。
 */
Std_ReturnType Csm_EncryptData(Csm_ServiceIdType ServiceId,
                               const uint8 *pIn, uint32 Len, uint8 *pOut);

/**
 * @brief  按服务配置解密数据。
 */
Std_ReturnType Csm_DecryptData(Csm_ServiceIdType ServiceId,
                               const uint8 *pIn, uint32 Len, uint8 *pOut);

/**
 * @brief  按服务配置计算哈希/CRC32（CRC32 输出 4 字节大端）。
 */
Std_ReturnType Csm_CalculateHash(Csm_ServiceIdType ServiceId,
                                 const uint8 *pData, uint32 Len,
                                 uint8 *pHash);

/**
 * @brief  SecOC 专用 MAC 生成服务入口。
 */
Std_ReturnType Csm_SecOcGenerateMac(Csm_ServiceIdType ServiceId,
                                    const uint8 *pPduData, uint16 PduLen,
                                    uint8 *pMacOut);

/**
 * @brief  CRC32 服务入口。
 */
Std_ReturnType Csm_Crc32(const uint8 *pData, uint32 Len, uint32 *pCrc);

/**
 * @brief  读取服务配置（静态表副本）。
 */
Std_ReturnType Csm_GetServiceConfig(Csm_ServiceIdType ServiceId,
                                    Csm_ServiceConfigType *pConfig);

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
