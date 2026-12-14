/**
 * @file    CryIf.c
 * @brief   CryIf 实现：作业配置表 + 算法类别校验 + 驱动分发。
 */

#include "CryIf.h"
#include "Crypto.h"
#include "Det.h"

/*==============================================================================
 * 作业配置
 *============================================================================*/

/** @brief 单个作业的静态配置。 */
typedef struct CryIf_JobConfigType_tag {
    uint32 keyId;       /**< 默认密钥。 */
    uint8  algorithm;   /**< CRYIF_ALGO_* 算法类别。 */
} CryIf_JobConfigType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/**
 * 作业表：jobId 决定算法类别与默认密钥。
 * 0..3 MAC、4..7 对称加解密、8..11 哈希、12..15 不限。
 */
static const CryIf_JobConfigType CryIf_JobConfig[BSW_CFG_CSM_MAX_JOB] = {
    { 1UL, CRYIF_ALGO_MAC },
    { 1UL, CRYIF_ALGO_MAC },
    { 1UL, CRYIF_ALGO_MAC },
    { 1UL, CRYIF_ALGO_MAC },
    { 1UL, CRYIF_ALGO_CIPHER },
    { 1UL, CRYIF_ALGO_CIPHER },
    { 1UL, CRYIF_ALGO_CIPHER },
    { 1UL, CRYIF_ALGO_CIPHER },
    { 1UL, CRYIF_ALGO_HASH },
    { 1UL, CRYIF_ALGO_HASH },
    { 1UL, CRYIF_ALGO_HASH },
    { 1UL, CRYIF_ALGO_HASH },
    { 1UL, CRYIF_ALGO_ANY },
    { 1UL, CRYIF_ALGO_ANY },
    { 1UL, CRYIF_ALGO_ANY },
    { 1UL, CRYIF_ALGO_ANY }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static CryIf_JobStatusType CryIf_JobStatus[BSW_CFG_CSM_MAX_JOB];
static boolean CryIf_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  作业号合法性检查。
 */
static boolean CryIf_IsValidJob(uint32 jobId)
{
    return (jobId < (uint32)BSW_CFG_CSM_MAX_JOB) ? TRUE : FALSE;
}

/**
 * @brief  解析实际使用的密钥：CRYIF_KEY_FROM_JOB 时取作业默认密钥。
 */
static uint32 CryIf_ResolveKey(uint32 jobId, uint32 keyId)
{
    if (keyId == CRYIF_KEY_FROM_JOB) {
        return CryIf_JobConfig[jobId].keyId;
    }
    return keyId;
}

/**
 * @brief  作业算法类别检查。
 */
static boolean CryIf_CheckAlgorithm(uint32 jobId, uint8 required)
{
    uint8 configured = CryIf_JobConfig[jobId].algorithm;

    return ((configured == CRYIF_ALGO_ANY) || (configured == required))
               ? TRUE : FALSE;
}

/**
 * @brief  作业公共入口检查。
 */
static Std_ReturnType CryIf_Prepare(uint32 jobId, uint8 required, uint8 apiId)
{
    if (CryIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (CryIf_IsValidJob(jobId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (CryIf_CheckAlgorithm(jobId, required) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    return E_OK;
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void CryIf_Init(void)
{
    uint32 jobId;

    for (jobId = 0U; jobId < (uint32)BSW_CFG_CSM_MAX_JOB; ++jobId) {
        CryIf_JobStatus[jobId] = CRYIF_JOB_IDLE;
    }
    CryIf_Initialized = TRUE;
}

Std_ReturnType CryIf_MacGenerate(uint32 jobId, uint32 keyId, const uint8 *data,
                                 uint32 length, uint8 *mac, uint32 *macLength)
{
    Std_ReturnType result;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_MAC, CRYIF_API_MAC_GENERATE) != E_OK) {
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = Crypto_MacGenerate(CryIf_ResolveKey(jobId, keyId), data, length,
                                mac, macLength);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

Std_ReturnType CryIf_MacVerify(uint32 jobId, uint32 keyId, const uint8 *data,
                               uint32 length, const uint8 *mac,
                               uint32 macLength)
{
    Std_ReturnType result;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_MAC, CRYIF_API_MAC_VERIFY) != E_OK) {
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = Crypto_MacVerify(CryIf_ResolveKey(jobId, keyId), data, length,
                              mac, macLength);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

Std_ReturnType CryIf_Encrypt(uint32 jobId, uint32 keyId, const uint8 *plain,
                             uint32 length, uint8 *cipher)
{
    Std_ReturnType result;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_CIPHER, CRYIF_API_ENCRYPT) != E_OK) {
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = Crypto_Encrypt(CryIf_ResolveKey(jobId, keyId), plain, length,
                            cipher);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

Std_ReturnType CryIf_Decrypt(uint32 jobId, uint32 keyId, const uint8 *cipher,
                             uint32 length, uint8 *plain)
{
    Std_ReturnType result;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_CIPHER, CRYIF_API_DECRYPT) != E_OK) {
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = Crypto_Decrypt(CryIf_ResolveKey(jobId, keyId), cipher, length,
                            plain);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

Std_ReturnType CryIf_Hash(uint32 jobId, uint32 keyId, const uint8 *data,
                          uint32 length, uint8 *digest, uint32 *digestLength)
{
    Std_ReturnType result;

    (void)keyId;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_HASH, CRYIF_API_HASH) != E_OK) {
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = Crypto_Hash(data, length, digest, digestLength);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

CryIf_JobStatusType CryIf_GetJobStatus(uint32 jobId)
{
    if (CryIf_IsValidJob(jobId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_GET_JOB_STATUS,
                       BSW_E_PARAM_ID);
        return CRYIF_JOB_IDLE;
    }
    return CryIf_JobStatus[jobId];
}

void CryIf_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }

    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CRYIF;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
