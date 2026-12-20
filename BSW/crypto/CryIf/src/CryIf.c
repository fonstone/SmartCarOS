/**
 * @file    CryIf.c
 * @brief   CryIf 实现：多驱动表、密钥映射路由、算法分派与静态异步作业队列。
 */

#include "CryIf.h"
#include "Crypto.h"
#include "Det.h"

/** @brief 密钥映射表容量（与 KeyM 密钥数一致）。 */
#define CRYIF_KEYMAP_NUM        ((uint32)BSW_CFG_KEYM_MAX_KEY)
/** @brief 异步队列深度。 */
#define CRYIF_ASYNC_DEPTH       ((uint32)BSW_CFG_CRYIF_JOB_QUEUE_DEPTH)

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
 * 内部类型
 *============================================================================*/

/** @brief 单次操作解析出的路由结果。 */
typedef struct CryIf_RouteType_tag {
    const CryIf_DrvFuncType *pDrv;
    uint8  drvIdx;
    uint32 keySlot;
    uint8  algId;
} CryIf_RouteType;

/** @brief 异步作业操作码。 */
#define CRYIF_ASYNC_OP_MAC_GENERATE ((uint8)1U)
#define CRYIF_ASYNC_OP_MAC_VERIFY   ((uint8)2U)
#define CRYIF_ASYNC_OP_ENCRYPT      ((uint8)3U)
#define CRYIF_ASYNC_OP_DECRYPT      ((uint8)4U)
#define CRYIF_ASYNC_OP_HASH         ((uint8)5U)

/** @brief 异步作业控制块。 */
typedef struct CryIf_AsyncJobType_tag {
    uint8        op;
    uint32       jobId;
    uint8        drvIdx;
    uint32       keySlot;
    uint8        algId;
    const uint8 *data;
    uint32       length;
    const uint8 *aux;
    uint32       auxLength;
    uint8       *out;
    uint32      *outLength;
    uint32       outCapacity;
} CryIf_AsyncJobType;

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static CryIf_JobStatusType CryIf_JobStatus[BSW_CFG_CSM_MAX_JOB];
static CryIf_DrvFuncType CryIf_DrvTable[BSW_CFG_CRYIF_MAX_DRV];
static CryIf_KeyMapType CryIf_KeyMapTable[CRYIF_KEYMAP_NUM];
static CryIf_AsyncJobType CryIf_AsyncQueue[CRYIF_ASYNC_DEPTH];
static uint32 CryIf_AsyncHead;
static uint32 CryIf_AsyncCount;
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
    if (CryIf_JobStatus[jobId] == CRYIF_JOB_BUSY) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    return E_OK;
}

/**
 * @brief  算法标识是否合法。
 */
static boolean CryIf_IsValidAlg(uint8 algId)
{
    return (algId <= (uint8)CRYIF_ALG_ANY) ? TRUE : FALSE;
}

/**
 * @brief  算法所属类别。
 */
static uint8 CryIf_AlgCategory(uint8 algId)
{
    switch (algId) {
    case CRYIF_ALG_AES_128_ECB:
    case CRYIF_ALG_AES_128_CBC:
    case CRYIF_ALG_AES_128_CTR:
        return CRYIF_ALGO_CIPHER;
    case CRYIF_ALG_AES_CMAC_128:
    case CRYIF_ALG_HMAC_SHA256:
        return CRYIF_ALGO_MAC;
    case CRYIF_ALG_SHA256:
    case CRYIF_ALG_CRC32:
        return CRYIF_ALGO_HASH;
    default:
        return CRYIF_ALGO_ANY;
    }
}

/**
 * @brief  作业类别对应的默认算法。
 */
static uint8 CryIf_DefaultAlg(uint8 required)
{
    if (required == CRYIF_ALGO_MAC) {
        return CRYIF_ALG_AES_CMAC_128;
    }
    if (required == CRYIF_ALGO_CIPHER) {
        return CRYIF_ALG_AES_128_CTR;
    }
    if (required == CRYIF_ALGO_HASH) {
        return CRYIF_ALG_SHA256;
    }
    return CRYIF_ALG_ANY;
}

/**
 * @brief  查找密钥映射项。
 */
static const CryIf_KeyMapType *CryIf_FindKeyMap(uint32 keyId)
{
    uint32 i;

    for (i = 0U; i < CRYIF_KEYMAP_NUM; ++i) {
        if (CryIf_KeyMapTable[i].keyId == keyId) {
            return &CryIf_KeyMapTable[i];
        }
    }
    return NULL_PTR;
}

/**
 * @brief  解析密钥路由与目标算法。
 */
static Std_ReturnType CryIf_ResolveRoute(uint32 jobId, uint32 keyId,
                                         uint8 required, uint8 requestedAlg,
                                         uint8 apiId, CryIf_RouteType *route)
{
    const CryIf_KeyMapType *pMap;
    uint32 actualKey = CryIf_ResolveKey(jobId, keyId);
    uint8 alg;

    pMap = CryIf_FindKeyMap(actualKey);
    if (pMap == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((pMap->drvIdx >= (uint8)BSW_CFG_CRYIF_MAX_DRV) ||
        (CryIf_IsValidAlg(requestedAlg) == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }

    if (pMap->algId != CRYIF_ALG_ANY) {
        if (CryIf_AlgCategory(pMap->algId) != required) {
            BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_CONFIG);
            return E_NOT_OK;
        }
        if ((requestedAlg != CRYIF_ALG_ANY) &&
            (requestedAlg != pMap->algId)) {
            BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_CONFIG);
            return E_NOT_OK;
        }
        alg = pMap->algId;
    } else if (requestedAlg == CRYIF_ALG_ANY) {
        alg = CryIf_DefaultAlg(required);
    } else {
        if (CryIf_AlgCategory(requestedAlg) != required) {
            BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_CONFIG);
            return E_NOT_OK;
        }
        alg = requestedAlg;
    }

    route->pDrv = &CryIf_DrvTable[pMap->drvIdx];
    route->drvIdx = pMap->drvIdx;
    route->keySlot = pMap->drvKeySlot;
    route->algId = alg;
    return E_OK;
}

/**
 * @brief  按路由执行哈希/CRC32 计算。
 */
static Std_ReturnType CryIf_ExecuteHash(const CryIf_RouteType *route,
                                        const uint8 *data, uint32 length,
                                        uint8 *digest, uint32 *digestLength,
                                        uint8 apiId)
{
    if ((digest == NULL_PTR) || (digestLength == NULL_PTR) ||
        ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (route->algId == CRYIF_ALG_CRC32) {
        uint32 crc = 0U;
        Std_ReturnType result;

        if (*digestLength < CRYPTO_CRC32_LEN) {
            BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_LENGTH);
            return E_NOT_OK;
        }
        if (route->pDrv->Crc32Calculate == NULL_PTR) {
            BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_CONFIG);
            return E_NOT_OK;
        }
        result = route->pDrv->Crc32Calculate(data, length, &crc);
        if (result != E_OK) {
            return result;
        }
        digest[0] = (uint8)(crc >> 24U);
        digest[1] = (uint8)(crc >> 16U);
        digest[2] = (uint8)(crc >> 8U);
        digest[3] = (uint8)crc;
        *digestLength = CRYPTO_CRC32_LEN;
        return E_OK;
    }

    if (route->pDrv->HashCalculate == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    return route->pDrv->HashCalculate(data, length, digest, digestLength);
}

/**
 * @brief  执行一条异步作业。
 */
static Std_ReturnType CryIf_ExecuteAsync(const CryIf_AsyncJobType *job)
{
    const CryIf_DrvFuncType *pDrv = &CryIf_DrvTable[job->drvIdx];

    if (job->op == CRYIF_ASYNC_OP_MAC_GENERATE) {
        if (pDrv->MacGenerate == NULL_PTR) {
            return E_NOT_OK;
        }
        if (job->outLength != NULL_PTR) {
            return pDrv->MacGenerate(job->keySlot, job->algId, job->data,
                                     job->length, job->out, job->outLength);
        }
        {
            uint32 length = job->outCapacity;

            return pDrv->MacGenerate(job->keySlot, job->algId, job->data,
                                     job->length, job->out, &length);
        }
    }
    if (job->op == CRYIF_ASYNC_OP_MAC_VERIFY) {
        if (pDrv->MacVerify == NULL_PTR) {
            return E_NOT_OK;
        }
        return pDrv->MacVerify(job->keySlot, job->algId, job->data,
                               job->length, job->aux, job->auxLength);
    }
    if (job->op == CRYIF_ASYNC_OP_ENCRYPT) {
        if (pDrv->Encrypt == NULL_PTR) {
            return E_NOT_OK;
        }
        return pDrv->Encrypt(job->keySlot, job->algId, job->data,
                             job->length, job->out);
    }
    if (job->op == CRYIF_ASYNC_OP_DECRYPT) {
        if (pDrv->Decrypt == NULL_PTR) {
            return E_NOT_OK;
        }
        return pDrv->Decrypt(job->keySlot, job->algId, job->data,
                             job->length, job->out);
    }
    if (job->op == CRYIF_ASYNC_OP_HASH) {
        CryIf_RouteType route;

        route.pDrv = pDrv;
        route.drvIdx = job->drvIdx;
        route.keySlot = job->keySlot;
        route.algId = job->algId;
        return CryIf_ExecuteHash(&route, job->data, job->length, job->out,
                                 job->outLength, CRYIF_API_ASYNC_HASH);
    }
    return E_NOT_OK;
}

/**
 * @brief  作业入队。
 */
static Std_ReturnType CryIf_AsyncEnqueue(const CryIf_AsyncJobType *job,
                                         uint8 apiId)
{
    uint32 slot;

    if (CryIf_AsyncCount >= CRYIF_ASYNC_DEPTH) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, apiId, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    slot = (CryIf_AsyncHead + CryIf_AsyncCount) % CRYIF_ASYNC_DEPTH;
    CryIf_AsyncQueue[slot] = *job;
    ++CryIf_AsyncCount;
    CryIf_JobStatus[job->jobId] = CRYIF_JOB_BUSY;
    return E_OK;
}

/**
 * @brief  异步作业公共校验：参数、作业、路由。
 */
static Std_ReturnType CryIf_AsyncPrepare(uint32 jobId, uint32 keyId,
                                         uint8 required, uint8 requestedAlg,
                                         uint8 apiId, CryIf_RouteType *route)
{
    if (CryIf_Prepare(jobId, required, apiId) != E_OK) {
        return E_NOT_OK;
    }
    return CryIf_ResolveRoute(jobId, keyId, required, requestedAlg, apiId,
                              route);
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void CryIf_Init(void)
{
    uint32 i;

    for (i = 0U; i < (uint32)BSW_CFG_CSM_MAX_JOB; ++i) {
        CryIf_JobStatus[i] = CRYIF_JOB_IDLE;
    }
    for (i = 0U; i < (uint32)BSW_CFG_CRYIF_MAX_DRV; ++i) {
        CryIf_DrvTable[i].MacGenerate = NULL_PTR;
        CryIf_DrvTable[i].MacVerify = NULL_PTR;
        CryIf_DrvTable[i].Encrypt = NULL_PTR;
        CryIf_DrvTable[i].Decrypt = NULL_PTR;
        CryIf_DrvTable[i].HashCalculate = NULL_PTR;
        CryIf_DrvTable[i].Crc32Calculate = NULL_PTR;
        CryIf_DrvTable[i].RandomGenerate = NULL_PTR;
    }
    CryIf_DrvTable[0].MacGenerate = Crypto_MacGenerateAlg;
    CryIf_DrvTable[0].MacVerify = Crypto_MacVerifyAlg;
    CryIf_DrvTable[0].Encrypt = Crypto_EncryptAlg;
    CryIf_DrvTable[0].Decrypt = Crypto_DecryptAlg;
    CryIf_DrvTable[0].HashCalculate = Crypto_Hash;
    CryIf_DrvTable[0].Crc32Calculate = Crypto_Crc32;
    CryIf_DrvTable[0].RandomGenerate = Crypto_RandomGenerate;

    for (i = 0U; i < CRYIF_KEYMAP_NUM; ++i) {
        CryIf_KeyMapTable[i].keyId = i;
        CryIf_KeyMapTable[i].drvIdx = 0U;
        CryIf_KeyMapTable[i].drvKeySlot = i;
        CryIf_KeyMapTable[i].algId = CRYIF_ALG_ANY;
    }
    for (i = 0U; i < CRYIF_ASYNC_DEPTH; ++i) {
        CryIf_AsyncQueue[i].op = 0U;
        CryIf_AsyncQueue[i].jobId = 0U;
    }
    CryIf_AsyncHead = 0U;
    CryIf_AsyncCount = 0U;
    CryIf_Initialized = TRUE;
}

Std_ReturnType CryIf_RegisterDriver(uint8 drvIdx,
                                    const CryIf_DrvFuncType *pDrvFuncs)
{
    if (CryIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_REGISTER_DRIVER,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((drvIdx >= (uint8)BSW_CFG_CRYIF_MAX_DRV) ||
        (pDrvFuncs == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_REGISTER_DRIVER,
                       (pDrvFuncs == NULL_PTR) ? BSW_E_PARAM_POINTER
                                               : BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((pDrvFuncs->MacGenerate == NULL_PTR) ||
        (pDrvFuncs->MacVerify == NULL_PTR) ||
        (pDrvFuncs->Encrypt == NULL_PTR) ||
        (pDrvFuncs->Decrypt == NULL_PTR) ||
        (pDrvFuncs->HashCalculate == NULL_PTR) ||
        (pDrvFuncs->Crc32Calculate == NULL_PTR) ||
        (pDrvFuncs->RandomGenerate == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_REGISTER_DRIVER,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    CryIf_DrvTable[drvIdx] = *pDrvFuncs;
    return E_OK;
}

Std_ReturnType CryIf_SetKeyRoute(uint32 keyId, uint8 drvIdx,
                                 uint32 drvKeySlot, CryIf_AlgIdType algId)
{
    uint32 i;

    if (CryIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_SET_KEY_ROUTE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((drvIdx >= (uint8)BSW_CFG_CRYIF_MAX_DRV) ||
        (CryIf_IsValidAlg(algId) == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_SET_KEY_ROUTE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    for (i = 0U; i < CRYIF_KEYMAP_NUM; ++i) {
        if (CryIf_KeyMapTable[i].keyId == keyId) {
            CryIf_KeyMapTable[i].drvIdx = drvIdx;
            CryIf_KeyMapTable[i].drvKeySlot = drvKeySlot;
            CryIf_KeyMapTable[i].algId = algId;
            return E_OK;
        }
    }
    BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_SET_KEY_ROUTE,
                   BSW_E_PARAM_ID);
    return E_NOT_OK;
}

Std_ReturnType CryIf_MacGenerateAlg(uint32 jobId, uint32 keyId,
                                    CryIf_AlgIdType algId, const uint8 *data,
                                    uint32 length, uint8 *mac,
                                    uint32 *macLength)
{
    CryIf_RouteType route;
    Std_ReturnType result;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_MAC, CRYIF_API_MAC_GENERATE) != E_OK) {
        return E_NOT_OK;
    }
    if (CryIf_ResolveRoute(jobId, keyId, CRYIF_ALGO_MAC, algId,
                           CRYIF_API_MAC_GENERATE, &route) != E_OK) {
        return E_NOT_OK;
    }
    if (route.pDrv->MacGenerate == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_MAC_GENERATE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = route.pDrv->MacGenerate(route.keySlot, route.algId, data,
                                     length, mac, macLength);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

Std_ReturnType CryIf_MacGenerate(uint32 jobId, uint32 keyId, const uint8 *data,
                                 uint32 length, uint8 *mac, uint32 *macLength)
{
    return CryIf_MacGenerateAlg(jobId, keyId, CRYIF_ALG_ANY, data, length,
                                mac, macLength);
}

Std_ReturnType CryIf_MacVerifyAlg(uint32 jobId, uint32 keyId,
                                  CryIf_AlgIdType algId, const uint8 *data,
                                  uint32 length, const uint8 *mac,
                                  uint32 macLength)
{
    CryIf_RouteType route;
    Std_ReturnType result;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_MAC, CRYIF_API_MAC_VERIFY) != E_OK) {
        return E_NOT_OK;
    }
    if (CryIf_ResolveRoute(jobId, keyId, CRYIF_ALGO_MAC, algId,
                           CRYIF_API_MAC_VERIFY, &route) != E_OK) {
        return E_NOT_OK;
    }
    if (route.pDrv->MacVerify == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_MAC_VERIFY,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = route.pDrv->MacVerify(route.keySlot, route.algId, data, length,
                                   mac, macLength);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

Std_ReturnType CryIf_MacVerify(uint32 jobId, uint32 keyId, const uint8 *data,
                               uint32 length, const uint8 *mac,
                               uint32 macLength)
{
    return CryIf_MacVerifyAlg(jobId, keyId, CRYIF_ALG_ANY, data, length,
                              mac, macLength);
}

Std_ReturnType CryIf_EncryptAlg(uint32 jobId, uint32 keyId,
                                CryIf_AlgIdType algId, const uint8 *plain,
                                uint32 length, uint8 *cipher)
{
    CryIf_RouteType route;
    Std_ReturnType result;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_CIPHER, CRYIF_API_ENCRYPT) != E_OK) {
        return E_NOT_OK;
    }
    if (CryIf_ResolveRoute(jobId, keyId, CRYIF_ALGO_CIPHER, algId,
                           CRYIF_API_ENCRYPT, &route) != E_OK) {
        return E_NOT_OK;
    }
    if (route.pDrv->Encrypt == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_ENCRYPT,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = route.pDrv->Encrypt(route.keySlot, route.algId, plain, length,
                                 cipher);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

Std_ReturnType CryIf_Encrypt(uint32 jobId, uint32 keyId, const uint8 *plain,
                             uint32 length, uint8 *cipher)
{
    return CryIf_EncryptAlg(jobId, keyId, CRYIF_ALG_ANY, plain, length,
                            cipher);
}

Std_ReturnType CryIf_DecryptAlg(uint32 jobId, uint32 keyId,
                                CryIf_AlgIdType algId, const uint8 *cipher,
                                uint32 length, uint8 *plain)
{
    CryIf_RouteType route;
    Std_ReturnType result;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_CIPHER, CRYIF_API_DECRYPT) != E_OK) {
        return E_NOT_OK;
    }
    if (CryIf_ResolveRoute(jobId, keyId, CRYIF_ALGO_CIPHER, algId,
                           CRYIF_API_DECRYPT, &route) != E_OK) {
        return E_NOT_OK;
    }
    if (route.pDrv->Decrypt == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_DECRYPT,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = route.pDrv->Decrypt(route.keySlot, route.algId, cipher, length,
                                 plain);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

Std_ReturnType CryIf_Decrypt(uint32 jobId, uint32 keyId, const uint8 *cipher,
                             uint32 length, uint8 *plain)
{
    return CryIf_DecryptAlg(jobId, keyId, CRYIF_ALG_ANY, cipher, length,
                            plain);
}

Std_ReturnType CryIf_Hash(uint32 jobId, uint32 keyId, const uint8 *data,
                          uint32 length, uint8 *digest, uint32 *digestLength)
{
    CryIf_RouteType route;
    Std_ReturnType result;

    if (CryIf_Prepare(jobId, CRYIF_ALGO_HASH, CRYIF_API_HASH) != E_OK) {
        return E_NOT_OK;
    }
    if (CryIf_ResolveRoute(jobId, keyId, CRYIF_ALGO_HASH, CRYIF_ALG_ANY,
                           CRYIF_API_HASH, &route) != E_OK) {
        return E_NOT_OK;
    }

    CryIf_JobStatus[jobId] = CRYIF_JOB_BUSY;
    result = CryIf_ExecuteHash(&route, data, length, digest, digestLength,
                               CRYIF_API_HASH);
    CryIf_JobStatus[jobId] = (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
    return result;
}

Std_ReturnType CryIf_HashCalculate(const uint8 *data, uint32 length,
                                   uint8 *digest)
{
    uint32 digestLength = CRYPTO_SHA256_LEN;
    Std_ReturnType result;

    if ((data == NULL_PTR) && (length != 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_HASH_CALCULATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (digest == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_HASH_CALCULATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (CryIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_HASH_CALCULATE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (CryIf_DrvTable[0].HashCalculate == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_HASH_CALCULATE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    result = CryIf_DrvTable[0].HashCalculate(data, length, digest,
                                             &digestLength);
    return result;
}

Std_ReturnType CryIf_Crc32(const uint8 *data, uint32 length, uint32 *crc)
{
    if ((crc == NULL_PTR) || ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_CRC32,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (CryIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_CRC32,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (CryIf_DrvTable[0].Crc32Calculate == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_CRC32,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    return CryIf_DrvTable[0].Crc32Calculate(data, length, crc);
}

Std_ReturnType CryIf_RandomGenerate(uint8 *buf, uint32 length)
{
    if (buf == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_RANDOM_GENERATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (CryIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_RANDOM_GENERATE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (CryIf_DrvTable[0].RandomGenerate == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_RANDOM_GENERATE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    return CryIf_DrvTable[0].RandomGenerate(buf, length);
}

Std_ReturnType CryIf_AsyncMacGenerateEx(uint32 jobId, uint32 keyId,
                                        CryIf_AlgIdType algId,
                                        const uint8 *data, uint32 length,
                                        uint8 *mac, uint32 *macLength)
{
    CryIf_RouteType route;
    CryIf_AsyncJobType job;

    if ((mac == NULL_PTR) || (macLength == NULL_PTR) ||
        ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_ASYNC_MAC_GENERATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (CryIf_AsyncPrepare(jobId, keyId, CRYIF_ALGO_MAC, algId,
                           CRYIF_API_ASYNC_MAC_GENERATE, &route) != E_OK) {
        return E_NOT_OK;
    }

    job.op = CRYIF_ASYNC_OP_MAC_GENERATE;
    job.jobId = jobId;
    job.drvIdx = route.drvIdx;
    job.keySlot = route.keySlot;
    job.algId = route.algId;
    job.data = data;
    job.length = length;
    job.aux = NULL_PTR;
    job.auxLength = 0U;
    job.out = mac;
    job.outLength = macLength;
    job.outCapacity = 0U;
    return CryIf_AsyncEnqueue(&job, CRYIF_API_ASYNC_MAC_GENERATE);
}

Std_ReturnType CryIf_AsyncMacGenerate(uint32 jobId, uint32 keyId,
                                      const uint8 *data, uint32 length,
                                      uint8 *mac)
{
    CryIf_RouteType route;
    CryIf_AsyncJobType job;

    if ((mac == NULL_PTR) || ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_ASYNC_MAC_GENERATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (CryIf_AsyncPrepare(jobId, keyId, CRYIF_ALGO_MAC, CRYIF_ALG_ANY,
                           CRYIF_API_ASYNC_MAC_GENERATE, &route) != E_OK) {
        return E_NOT_OK;
    }

    job.op = CRYIF_ASYNC_OP_MAC_GENERATE;
    job.jobId = jobId;
    job.drvIdx = route.drvIdx;
    job.keySlot = route.keySlot;
    job.algId = route.algId;
    job.data = data;
    job.length = length;
    job.aux = NULL_PTR;
    job.auxLength = 0U;
    job.out = mac;
    job.outLength = NULL_PTR;
    job.outCapacity = CRYPTO_AES_CMAC_LEN;
    return CryIf_AsyncEnqueue(&job, CRYIF_API_ASYNC_MAC_GENERATE);
}

Std_ReturnType CryIf_AsyncMacVerify(uint32 jobId, uint32 keyId,
                                    CryIf_AlgIdType algId, const uint8 *data,
                                    uint32 length, const uint8 *mac,
                                    uint32 macLength)
{
    CryIf_RouteType route;
    CryIf_AsyncJobType job;

    if ((mac == NULL_PTR) || ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_ASYNC_MAC_VERIFY,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (CryIf_AsyncPrepare(jobId, keyId, CRYIF_ALGO_MAC, algId,
                           CRYIF_API_ASYNC_MAC_VERIFY, &route) != E_OK) {
        return E_NOT_OK;
    }

    job.op = CRYIF_ASYNC_OP_MAC_VERIFY;
    job.jobId = jobId;
    job.drvIdx = route.drvIdx;
    job.keySlot = route.keySlot;
    job.algId = route.algId;
    job.data = data;
    job.length = length;
    job.aux = mac;
    job.auxLength = macLength;
    job.out = NULL_PTR;
    job.outLength = NULL_PTR;
    job.outCapacity = 0U;
    return CryIf_AsyncEnqueue(&job, CRYIF_API_ASYNC_MAC_VERIFY);
}

Std_ReturnType CryIf_AsyncEncrypt(uint32 jobId, uint32 keyId,
                                  CryIf_AlgIdType algId, const uint8 *plain,
                                  uint32 length, uint8 *cipher)
{
    CryIf_RouteType route;
    CryIf_AsyncJobType job;

    if ((plain == NULL_PTR) || (cipher == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_ASYNC_ENCRYPT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (CryIf_AsyncPrepare(jobId, keyId, CRYIF_ALGO_CIPHER, algId,
                           CRYIF_API_ASYNC_ENCRYPT, &route) != E_OK) {
        return E_NOT_OK;
    }

    job.op = CRYIF_ASYNC_OP_ENCRYPT;
    job.jobId = jobId;
    job.drvIdx = route.drvIdx;
    job.keySlot = route.keySlot;
    job.algId = route.algId;
    job.data = plain;
    job.length = length;
    job.aux = NULL_PTR;
    job.auxLength = 0U;
    job.out = cipher;
    job.outLength = NULL_PTR;
    job.outCapacity = 0U;
    return CryIf_AsyncEnqueue(&job, CRYIF_API_ASYNC_ENCRYPT);
}

Std_ReturnType CryIf_AsyncDecrypt(uint32 jobId, uint32 keyId,
                                  CryIf_AlgIdType algId, const uint8 *cipher,
                                  uint32 length, uint8 *plain)
{
    CryIf_RouteType route;
    CryIf_AsyncJobType job;

    if ((cipher == NULL_PTR) || (plain == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_ASYNC_DECRYPT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (CryIf_AsyncPrepare(jobId, keyId, CRYIF_ALGO_CIPHER, algId,
                           CRYIF_API_ASYNC_DECRYPT, &route) != E_OK) {
        return E_NOT_OK;
    }

    job.op = CRYIF_ASYNC_OP_DECRYPT;
    job.jobId = jobId;
    job.drvIdx = route.drvIdx;
    job.keySlot = route.keySlot;
    job.algId = route.algId;
    job.data = cipher;
    job.length = length;
    job.aux = NULL_PTR;
    job.auxLength = 0U;
    job.out = plain;
    job.outLength = NULL_PTR;
    job.outCapacity = 0U;
    return CryIf_AsyncEnqueue(&job, CRYIF_API_ASYNC_DECRYPT);
}

Std_ReturnType CryIf_AsyncHash(uint32 jobId, uint32 keyId,
                               const uint8 *data, uint32 length, uint8 *digest,
                               uint32 *digestLength)
{
    CryIf_RouteType route;
    CryIf_AsyncJobType job;

    if ((digest == NULL_PTR) || (digestLength == NULL_PTR) ||
        ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_ASYNC_HASH,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (CryIf_AsyncPrepare(jobId, keyId, CRYIF_ALGO_HASH, CRYIF_ALG_ANY,
                           CRYIF_API_ASYNC_HASH, &route) != E_OK) {
        return E_NOT_OK;
    }

    job.op = CRYIF_ASYNC_OP_HASH;
    job.jobId = jobId;
    job.drvIdx = route.drvIdx;
    job.keySlot = route.keySlot;
    job.algId = route.algId;
    job.data = data;
    job.length = length;
    job.aux = NULL_PTR;
    job.auxLength = 0U;
    job.out = digest;
    job.outLength = digestLength;
    job.outCapacity = 0U;
    return CryIf_AsyncEnqueue(&job, CRYIF_API_ASYNC_HASH);
}

void CryIf_MainFunction(void)
{
    CryIf_AsyncJobType job;
    Std_ReturnType result;

    if ((CryIf_Initialized == FALSE) || (CryIf_AsyncCount == 0U)) {
        return;
    }

    job = CryIf_AsyncQueue[CryIf_AsyncHead];
    CryIf_AsyncHead = (CryIf_AsyncHead + 1U) % CRYIF_ASYNC_DEPTH;
    --CryIf_AsyncCount;

    result = CryIf_ExecuteAsync(&job);
    CryIf_JobStatus[job.jobId] =
        (result == E_OK) ? CRYIF_JOB_OK : CRYIF_JOB_FAILED;
}

Std_ReturnType CryIf_GetJobResult(uint32 jobId)
{
    if (CryIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_GET_JOB_RESULT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (CryIf_IsValidJob(jobId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYIF, CRYIF_API_GET_JOB_RESULT,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    return (CryIf_JobStatus[jobId] == CRYIF_JOB_OK) ? E_OK : E_NOT_OK;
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
