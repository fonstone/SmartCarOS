/**
 * @file    Csm.c
 * @brief   Csm 实现：同步作业执行 + 静态请求队列。
 */

#include "Csm.h"
#include "CryIf.h"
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
