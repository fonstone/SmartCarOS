/**
 * @file    Csm.c
 * @brief   Csm 实现：同步作业执行 + 静态请求队列。
 */

#include "Csm.h"
#include "CryIf.h"
#include "Crypto.h"
#include "Det.h"

/** @brief 请求队列深度（静态数组）。 */
#define CSM_QUEUE_SIZE          ((uint8)8U)

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief 作业操作类型。 */
typedef uint8 Csm_OperationType;
#define CSM_OP_NONE             ((Csm_OperationType)0U)
#define CSM_OP_MAC_GENERATE     ((Csm_OperationType)1U)
#define CSM_OP_MAC_VERIFY       ((Csm_OperationType)2U)
#define CSM_OP_ENCRYPT          ((Csm_OperationType)3U)
#define CSM_OP_DECRYPT          ((Csm_OperationType)4U)
#define CSM_OP_HASH             ((Csm_OperationType)5U)

/** @brief 排队中的作业请求（仅保存指针，不复制数据）。 */
typedef struct Csm_RequestType_tag {
    Csm_OperationType operation;
    uint32            jobId;
    uint32            keyId;
    const uint8      *input;
    uint32            inputLength;
    const uint8      *auxiliary;
    uint32            auxiliaryLength;
    uint8            *output;
    uint32           *lengthPtr;
} Csm_RequestType;

/** @brief 服务静态配置表：服务 ID -> 密钥/作业/算法/输出长度/权限。 */
#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const Csm_ServiceConfigType Csm_ServiceConfig[BSW_CFG_CSM_MAX_SERVICE] = {
    { CSM_SERVICE_SECOC_CMAC, 1UL, 0U, CRYIF_ALG_AES_CMAC_128, 16U, 16U, TRUE },
    { CSM_SERVICE_E2E_CRC, 0UL, 8U, CRYIF_ALG_CRC32, 4U, 0U, TRUE },
    { CSM_SERVICE_OTA_AES_CBC, 1UL, 4U, CRYIF_ALG_AES_128_CBC, 0U, 16U, TRUE },
    { CSM_SERVICE_DIAG_SECURITY, 1UL, 8U, CRYIF_ALG_SHA256, 32U, 0U, TRUE },
    { (Csm_ServiceIdType)4U, 0UL, 0U, CRYIF_ALG_ANY, 0U, 0U, FALSE },
    { (Csm_ServiceIdType)5U, 0UL, 0U, CRYIF_ALG_ANY, 0U, 0U, FALSE },
    { (Csm_ServiceIdType)6U, 0UL, 0U, CRYIF_ALG_ANY, 0U, 0U, FALSE },
    { (Csm_ServiceIdType)7U, 0UL, 0U, CRYIF_ALG_ANY, 0U, 0U, FALSE }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 Csm_JobStatus[BSW_CFG_CSM_MAX_JOB];
static Csm_RequestType Csm_Queue[CSM_QUEUE_SIZE];
static uint8 Csm_QueueHead;
static uint8 Csm_QueueCount;
static boolean Csm_Initialized;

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
static boolean Csm_IsValidJob(uint32 jobId)
{
    return (jobId < (uint32)BSW_CFG_CSM_MAX_JOB) ? TRUE : FALSE;
}

/**
 * @brief  公共入口检查：初始化状态与作业号。
 */
static Std_ReturnType Csm_CheckJob(uint32 jobId, uint8 apiId)
{
    if (Csm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, apiId, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Csm_IsValidJob(jobId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, apiId, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    return E_OK;
}

/**
 * @brief  执行一条作业请求。
 */
static Std_ReturnType Csm_Execute(const Csm_RequestType *request)
{
    switch (request->operation) {
    case CSM_OP_MAC_GENERATE:
        return CryIf_MacGenerate(request->jobId, request->keyId,
                                 request->input, request->inputLength,
                                 request->output, request->lengthPtr);
    case CSM_OP_MAC_VERIFY:
        return CryIf_MacVerify(request->jobId, request->keyId,
                               request->input, request->inputLength,
                               request->auxiliary, request->auxiliaryLength);
    case CSM_OP_ENCRYPT:
        return CryIf_Encrypt(request->jobId, request->keyId, request->input,
                             request->inputLength, request->output);
    case CSM_OP_DECRYPT:
        return CryIf_Decrypt(request->jobId, request->keyId, request->input,
                             request->inputLength, request->output);
    case CSM_OP_HASH:
        return CryIf_Hash(request->jobId, request->keyId, request->input,
                          request->inputLength, request->output,
                          request->lengthPtr);
    default:
        return E_NOT_OK;
    }
}

/**
 * @brief  提交作业：空闲则同步执行，忙则入队等待主函数。
 */
static Std_ReturnType Csm_Submit(const Csm_RequestType *request)
{
    Std_ReturnType result;
    uint8 status = Csm_JobStatus[request->jobId];

    if ((status == CSM_JOB_BUSY) || (status == CSM_JOB_PENDING)) {
        if (Csm_QueueCount >= CSM_QUEUE_SIZE) {
            BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_MAIN_FUNCTION,
                           BSW_E_PARAM_STATE);
            return E_NOT_OK;
        }
        Csm_Queue[(uint8)((Csm_QueueHead + Csm_QueueCount) % CSM_QUEUE_SIZE)] =
            *request;
        ++Csm_QueueCount;
        Csm_JobStatus[request->jobId] = CSM_JOB_PENDING;
        return E_OK;
    }

    Csm_JobStatus[request->jobId] = CSM_JOB_BUSY;
    result = Csm_Execute(request);
    Csm_JobStatus[request->jobId] =
        (result == E_OK) ? CSM_JOB_OK : CSM_JOB_FAILED;
    return result;
}

/**
 * @brief  查找并校验服务配置（初始化、范围、访问权限）。
 */
static const Csm_ServiceConfigType *Csm_GetService(Csm_ServiceIdType serviceId,
                                                   uint8 apiId)
{
    const Csm_ServiceConfigType *pCfg;

    if (Csm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, apiId, BSW_E_PARAM_UNINIT);
        return NULL_PTR;
    }
    if ((uint8)serviceId >= (uint8)CSM_SERVICE_MAX_NUM) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, apiId, BSW_E_PARAM_ID);
        return NULL_PTR;
    }
    pCfg = &Csm_ServiceConfig[serviceId];
    if (pCfg->accessAllowed == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, apiId, BSW_E_ACCESS_DENIED);
        return NULL_PTR;
    }
    return pCfg;
}

/**
 * @brief  服务作业开始：校验作业号并置 BUSY。
 */
static Std_ReturnType Csm_ServiceBegin(const Csm_ServiceConfigType *pCfg,
                                       uint8 apiId)
{
    if (Csm_IsValidJob((uint32)pCfg->jobId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, apiId, BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    if ((Csm_JobStatus[pCfg->jobId] == CSM_JOB_BUSY) ||
        (Csm_JobStatus[pCfg->jobId] == CSM_JOB_PENDING)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, apiId, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    Csm_JobStatus[pCfg->jobId] = CSM_JOB_BUSY;
    return E_OK;
}

/**
 * @brief  服务作业结束：写入 OK/FAILED。
 */
static void Csm_ServiceEnd(const Csm_ServiceConfigType *pCfg,
                           Std_ReturnType result)
{
    Csm_JobStatus[pCfg->jobId] =
        (result == E_OK) ? CSM_JOB_OK : CSM_JOB_FAILED;
}

/**
 * @brief  常数时间比较。
 */
static boolean Csm_ConstantTimeEqual(const uint8 *left, const uint8 *right,
                                     uint32 length)
{
    uint8 diff = 0U;
    uint32 i;

    for (i = 0U; i < length; ++i) {
        diff = (uint8)(diff | (uint8)(left[i] ^ right[i]));
    }
    return (diff == 0U) ? TRUE : FALSE;
}

/**
 * @brief  服务级 MAC 生成核心（输出长度按服务配置截断）。
 */
static Std_ReturnType Csm_ServiceMacCompute(const Csm_ServiceConfigType *pCfg,
                                            const uint8 *pData, uint32 Len,
                                            uint8 *pMac, uint8 apiId)
{
    uint8 fullMac[CRYPTO_HMAC_SHA256_LEN];
    uint32 fullLen = CRYPTO_HMAC_SHA256_LEN;
    Std_ReturnType result;
    uint32 i;

    if ((pCfg->macLen == 0U) ||
        (pCfg->macLen > (uint8)CRYPTO_HMAC_SHA256_LEN)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, apiId, BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    if (Csm_ServiceBegin(pCfg, apiId) != E_OK) {
        return E_NOT_OK;
    }

    result = CryIf_MacGenerateAlg((uint32)pCfg->jobId, pCfg->keyId,
                                  pCfg->algId, pData, Len, fullMac, &fullLen);
    if ((result == E_OK) && ((uint32)pCfg->macLen > fullLen)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, apiId, BSW_E_PARAM_CONFIG);
        result = E_NOT_OK;
    }
    if (result == E_OK) {
        for (i = 0U; i < (uint32)pCfg->macLen; ++i) {
            pMac[i] = fullMac[i];
        }
    }
    for (i = 0U; i < (uint32)CRYPTO_HMAC_SHA256_LEN; ++i) {
        fullMac[i] = 0U;
    }
    Csm_ServiceEnd(pCfg, result);
    return result;
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void Csm_Init(void)
{
    uint32 jobId;

    for (jobId = 0U; jobId < (uint32)BSW_CFG_CSM_MAX_JOB; ++jobId) {
        Csm_JobStatus[jobId] = CSM_JOB_IDLE;
    }
    for (jobId = 0U; jobId < (uint32)CSM_QUEUE_SIZE; ++jobId) {
        Csm_Queue[jobId].operation = CSM_OP_NONE;
        Csm_Queue[jobId].jobId = 0U;
        Csm_Queue[jobId].keyId = 0U;
        Csm_Queue[jobId].input = NULL_PTR;
        Csm_Queue[jobId].inputLength = 0U;
        Csm_Queue[jobId].auxiliary = NULL_PTR;
        Csm_Queue[jobId].auxiliaryLength = 0U;
        Csm_Queue[jobId].output = NULL_PTR;
        Csm_Queue[jobId].lengthPtr = NULL_PTR;
    }
    Csm_QueueHead = 0U;
    Csm_QueueCount = 0U;
    Csm_Initialized = TRUE;
}

void Csm_MainFunction(void)
{
    uint8 processed = 0U;

    if (Csm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_MAIN_FUNCTION,
                       BSW_E_PARAM_UNINIT);
        return;
    }

    while ((Csm_QueueCount > 0U) && (processed < CSM_QUEUE_SIZE)) {
        Csm_RequestType request = Csm_Queue[Csm_QueueHead];
        Std_ReturnType result;

        Csm_QueueHead = (uint8)((Csm_QueueHead + 1U) % CSM_QUEUE_SIZE);
        --Csm_QueueCount;

        Csm_JobStatus[request.jobId] = CSM_JOB_BUSY;
        result = Csm_Execute(&request);
        Csm_JobStatus[request.jobId] =
            (result == E_OK) ? CSM_JOB_OK : CSM_JOB_FAILED;
        ++processed;
    }
}

Std_ReturnType Csm_MacGenerate(uint32 jobId, uint32 keyId, const uint8 *data,
                               uint32 length, uint8 *mac, uint32 *macLength)
{
    Csm_RequestType request;

    if ((mac == NULL_PTR) || (macLength == NULL_PTR) ||
        ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_MAC_GENERATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Csm_CheckJob(jobId, CSM_API_MAC_GENERATE) != E_OK) {
        return E_NOT_OK;
    }

    request.operation = CSM_OP_MAC_GENERATE;
    request.jobId = jobId;
    request.keyId = keyId;
    request.input = data;
    request.inputLength = length;
    request.auxiliary = NULL_PTR;
    request.auxiliaryLength = 0U;
    request.output = mac;
    request.lengthPtr = macLength;

    return Csm_Submit(&request);
}

Std_ReturnType Csm_MacVerify(uint32 jobId, uint32 keyId, const uint8 *data,
                             uint32 length, const uint8 *mac, uint32 macLength)
{
    Csm_RequestType request;

    if ((mac == NULL_PTR) || ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_MAC_VERIFY,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Csm_CheckJob(jobId, CSM_API_MAC_VERIFY) != E_OK) {
        return E_NOT_OK;
    }

    request.operation = CSM_OP_MAC_VERIFY;
    request.jobId = jobId;
    request.keyId = keyId;
    request.input = data;
    request.inputLength = length;
    request.auxiliary = mac;
    request.auxiliaryLength = macLength;
    request.output = NULL_PTR;
    request.lengthPtr = NULL_PTR;

    return Csm_Submit(&request);
}

Std_ReturnType Csm_Encrypt(uint32 jobId, uint32 keyId, const uint8 *plain,
                           uint32 length, uint8 *cipher)
{
    Csm_RequestType request;

    if ((plain == NULL_PTR) || (cipher == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_ENCRYPT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Csm_CheckJob(jobId, CSM_API_ENCRYPT) != E_OK) {
        return E_NOT_OK;
    }

    request.operation = CSM_OP_ENCRYPT;
    request.jobId = jobId;
    request.keyId = keyId;
    request.input = plain;
    request.inputLength = length;
    request.auxiliary = NULL_PTR;
    request.auxiliaryLength = 0U;
    request.output = cipher;
    request.lengthPtr = NULL_PTR;

    return Csm_Submit(&request);
}

Std_ReturnType Csm_Decrypt(uint32 jobId, uint32 keyId, const uint8 *cipher,
                           uint32 length, uint8 *plain)
{
    Csm_RequestType request;

    if ((cipher == NULL_PTR) || (plain == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_DECRYPT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Csm_CheckJob(jobId, CSM_API_DECRYPT) != E_OK) {
        return E_NOT_OK;
    }

    request.operation = CSM_OP_DECRYPT;
    request.jobId = jobId;
    request.keyId = keyId;
    request.input = cipher;
    request.inputLength = length;
    request.auxiliary = NULL_PTR;
    request.auxiliaryLength = 0U;
    request.output = plain;
    request.lengthPtr = NULL_PTR;

    return Csm_Submit(&request);
}

Std_ReturnType Csm_Hash(uint32 jobId, uint32 keyId, const uint8 *data,
                        uint32 length, uint8 *digest, uint32 *digestLength)
{
    Csm_RequestType request;

    if ((digest == NULL_PTR) || (digestLength == NULL_PTR) ||
        ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_HASH, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Csm_CheckJob(jobId, CSM_API_HASH) != E_OK) {
        return E_NOT_OK;
    }

    request.operation = CSM_OP_HASH;
    request.jobId = jobId;
    request.keyId = keyId;
    request.input = data;
    request.inputLength = length;
    request.auxiliary = NULL_PTR;
    request.auxiliaryLength = 0U;
    request.output = digest;
    request.lengthPtr = digestLength;

    return Csm_Submit(&request);
}

Std_ReturnType Csm_GenerateMac(Csm_ServiceIdType ServiceId,
                               const uint8 *pData, uint32 Len, uint8 *pMac)
{
    const Csm_ServiceConfigType *pCfg;

    if ((pMac == NULL_PTR) || ((pData == NULL_PTR) && (Len != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_GENERATE_MAC,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    pCfg = Csm_GetService(ServiceId, CSM_API_GENERATE_MAC);
    if (pCfg == NULL_PTR) {
        return E_NOT_OK;
    }
    return Csm_ServiceMacCompute(pCfg, pData, Len, pMac, CSM_API_GENERATE_MAC);
}

Std_ReturnType Csm_SecOcGenerateMac(Csm_ServiceIdType ServiceId,
                                    const uint8 *pPduData, uint16 PduLen,
                                    uint8 *pMacOut)
{
    if ((pMacOut == NULL_PTR) || ((pPduData == NULL_PTR) && (PduLen != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_SECOC_GENERATE_MAC,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    return Csm_GenerateMac(ServiceId, pPduData, (uint32)PduLen, pMacOut);
}

Std_ReturnType Csm_VerifyMac(Csm_ServiceIdType ServiceId,
                             const uint8 *pData, uint32 Len,
                             const uint8 *pMac, boolean *pResult)
{
    const Csm_ServiceConfigType *pCfg;
    uint8 fullMac[CRYPTO_HMAC_SHA256_LEN];
    uint32 fullLen = CRYPTO_HMAC_SHA256_LEN;
    Std_ReturnType result;
    uint32 i;

    if ((pResult == NULL_PTR) || (pMac == NULL_PTR) ||
        ((pData == NULL_PTR) && (Len != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_VERIFY_MAC,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *pResult = FALSE;
    pCfg = Csm_GetService(ServiceId, CSM_API_VERIFY_MAC);
    if (pCfg == NULL_PTR) {
        return E_NOT_OK;
    }
    if ((pCfg->macLen == 0U) ||
        (pCfg->macLen > (uint8)CRYPTO_HMAC_SHA256_LEN)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_VERIFY_MAC,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    if (Csm_ServiceBegin(pCfg, CSM_API_VERIFY_MAC) != E_OK) {
        return E_NOT_OK;
    }

    result = CryIf_MacGenerateAlg((uint32)pCfg->jobId, pCfg->keyId,
                                  pCfg->algId, pData, Len, fullMac, &fullLen);
    if ((result == E_OK) && ((uint32)pCfg->macLen > fullLen)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_VERIFY_MAC,
                       BSW_E_PARAM_CONFIG);
        result = E_NOT_OK;
    }
    if (result == E_OK) {
        *pResult = Csm_ConstantTimeEqual(fullMac, pMac,
                                         (uint32)pCfg->macLen);
    }
    for (i = 0U; i < (uint32)CRYPTO_HMAC_SHA256_LEN; ++i) {
        fullMac[i] = 0U;
    }
    Csm_ServiceEnd(pCfg, result);
    return result;
}

Std_ReturnType Csm_EncryptData(Csm_ServiceIdType ServiceId,
                               const uint8 *pIn, uint32 Len, uint8 *pOut)
{
    const Csm_ServiceConfigType *pCfg;
    Std_ReturnType result;

    if ((pIn == NULL_PTR) || (pOut == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_ENCRYPT_DATA,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    pCfg = Csm_GetService(ServiceId, CSM_API_ENCRYPT_DATA);
    if (pCfg == NULL_PTR) {
        return E_NOT_OK;
    }
    if (Csm_ServiceBegin(pCfg, CSM_API_ENCRYPT_DATA) != E_OK) {
        return E_NOT_OK;
    }
    result = CryIf_EncryptAlg((uint32)pCfg->jobId, pCfg->keyId, pCfg->algId,
                              pIn, Len, pOut);
    Csm_ServiceEnd(pCfg, result);
    return result;
}

Std_ReturnType Csm_DecryptData(Csm_ServiceIdType ServiceId,
                               const uint8 *pIn, uint32 Len, uint8 *pOut)
{
    const Csm_ServiceConfigType *pCfg;
    Std_ReturnType result;

    if ((pIn == NULL_PTR) || (pOut == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_DECRYPT_DATA,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    pCfg = Csm_GetService(ServiceId, CSM_API_DECRYPT_DATA);
    if (pCfg == NULL_PTR) {
        return E_NOT_OK;
    }
    if (Csm_ServiceBegin(pCfg, CSM_API_DECRYPT_DATA) != E_OK) {
        return E_NOT_OK;
    }
    result = CryIf_DecryptAlg((uint32)pCfg->jobId, pCfg->keyId, pCfg->algId,
                              pIn, Len, pOut);
    Csm_ServiceEnd(pCfg, result);
    return result;
}

Std_ReturnType Csm_CalculateHash(Csm_ServiceIdType ServiceId,
                                 const uint8 *pData, uint32 Len,
                                 uint8 *pHash)
{
    const Csm_ServiceConfigType *pCfg;
    Std_ReturnType result;
    uint32 i;

    if ((pHash == NULL_PTR) || ((pData == NULL_PTR) && (Len != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_CALCULATE_HASH,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    pCfg = Csm_GetService(ServiceId, CSM_API_CALCULATE_HASH);
    if (pCfg == NULL_PTR) {
        return E_NOT_OK;
    }
    if (Csm_ServiceBegin(pCfg, CSM_API_CALCULATE_HASH) != E_OK) {
        return E_NOT_OK;
    }

    if (pCfg->algId == CRYIF_ALG_CRC32) {
        uint32 crc = 0U;

        if (pCfg->macLen != (uint8)CRYPTO_CRC32_LEN) {
            BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_CALCULATE_HASH,
                           BSW_E_PARAM_CONFIG);
            result = E_NOT_OK;
        } else {
            result = CryIf_Crc32(pData, Len, &crc);
            if (result == E_OK) {
                pHash[0] = (uint8)(crc >> 24U);
                pHash[1] = (uint8)(crc >> 16U);
                pHash[2] = (uint8)(crc >> 8U);
                pHash[3] = (uint8)crc;
            }
        }
    } else {
        uint8 full[CRYPTO_SHA256_LEN];
        uint32 fullLen = CRYPTO_SHA256_LEN;

        if ((pCfg->algId != CRYIF_ALG_SHA256) &&
            (pCfg->algId != CRYIF_ALG_ANY)) {
            BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_CALCULATE_HASH,
                           BSW_E_PARAM_CONFIG);
            result = E_NOT_OK;
        } else if ((pCfg->macLen == 0U) ||
                   (pCfg->macLen > (uint8)CRYPTO_SHA256_LEN)) {
            BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_CALCULATE_HASH,
                           BSW_E_PARAM_CONFIG);
            result = E_NOT_OK;
        } else {
            result = CryIf_Hash((uint32)pCfg->jobId, pCfg->keyId, pData, Len,
                                full, &fullLen);
            if (result == E_OK) {
                if ((uint32)pCfg->macLen > fullLen) {
                    BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_CALCULATE_HASH,
                                   BSW_E_PARAM_CONFIG);
                    result = E_NOT_OK;
                } else {
                    for (i = 0U; i < (uint32)pCfg->macLen; ++i) {
                        pHash[i] = full[i];
                    }
                }
            }
            for (i = 0U; i < CRYPTO_SHA256_LEN; ++i) {
                full[i] = 0U;
            }
        }
    }
    Csm_ServiceEnd(pCfg, result);
    return result;
}

Std_ReturnType Csm_Crc32(const uint8 *pData, uint32 Len, uint32 *pCrc)
{
    if ((pCrc == NULL_PTR) || ((pData == NULL_PTR) && (Len != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_CRC32,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Csm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_CRC32,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    return CryIf_Crc32(pData, Len, pCrc);
}

Std_ReturnType Csm_GetServiceConfig(Csm_ServiceIdType ServiceId,
                                    Csm_ServiceConfigType *pConfig)
{
    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_GET_SERVICE_CONFIG,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Csm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_GET_SERVICE_CONFIG,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((uint8)ServiceId >= (uint8)CSM_SERVICE_MAX_NUM) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_GET_SERVICE_CONFIG,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    *pConfig = Csm_ServiceConfig[ServiceId];
    return E_OK;
}

uint8 Csm_GetJobStatus(uint32 jobId)
{
    if (Csm_IsValidJob(jobId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_GET_JOB_STATUS,
                       BSW_E_PARAM_ID);
        return CSM_JOB_IDLE;
    }
    return Csm_JobStatus[jobId];
}

void Csm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CSM, CSM_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }

    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CSM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
