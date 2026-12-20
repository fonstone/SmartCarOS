/**
 * @file    SecOC.c
 * @brief   SecOC 实现：可配置新鲜度/MAC 尾部附加、抗重放、事件上报与统计。
 */

#include "SecOC.h"
#include "Fvm.h"
#include "Csm.h"
#include "IdsM.h"
#include "PduR.h"
#include "Det.h"

/** @brief 发送 MAC 缓冲（完整 32 字节，覆盖 CMAC16/HMAC32）。 */
#define SECOC_FULL_MAC_LEN          ((uint32)32U)

/* 只依赖 Com 的接收指示原型，避免把整个 Com 头文件引入安全模块。 */
extern void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/** @brief 安全 PDU 发送所使用的 PduR 路由（路由表：PDU 10 -> CanIf）。 */
#define SECOC_TX_PDU_ID             ((PduIdType)10U)
/** @brief 校验结果保持的主函数周期数。 */
#define SECOC_VERIFY_HOLD_CYCLES    ((uint8)5U)
/** @brief 兼容 MAC 作业号。 */
#define SECOC_MAC_JOB_ID            ((uint32)0U)
/** @brief 兼容密钥标识。 */
#define SECOC_MAC_KEY_ID            ((uint32)1U)

/** @brief 默认配置项（4 字节新鲜度 + 4 字节 MAC，尾部布局）。 */
#define SECOC_DEFAULT_PDU_ENTRY(i) \
    { (PduIdType)(i), (uint16)(i), SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID, \
      CSM_SERVICE_SECOC_CMAC, SECOC_FRESHNESS_LEN, SECOC_MAC_LEN, 0U, \
      SECOC_FRESHNESS_LEN, 0xFFFFFFFFUL, TRUE, TRUE }

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief 单个安全 PDU 的运行状态。 */
typedef struct SecOC_PduStateType_tag {
    Std_ReturnType verifyStatus;
    uint8          verifyHold;
    uint32         authFailures;
} SecOC_PduStateType;

/*==============================================================================
 * 默认/运行配置
 *============================================================================*/
#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const SecOC_PduConfigType SecOC_DefaultPduConfig[BSW_CFG_SECOC_MAX_PDU] = {
    SECOC_DEFAULT_PDU_ENTRY(0U), SECOC_DEFAULT_PDU_ENTRY(1U),
    SECOC_DEFAULT_PDU_ENTRY(2U), SECOC_DEFAULT_PDU_ENTRY(3U),
    SECOC_DEFAULT_PDU_ENTRY(4U), SECOC_DEFAULT_PDU_ENTRY(5U),
    SECOC_DEFAULT_PDU_ENTRY(6U), SECOC_DEFAULT_PDU_ENTRY(7U),
    SECOC_DEFAULT_PDU_ENTRY(8U), SECOC_DEFAULT_PDU_ENTRY(9U),
    SECOC_DEFAULT_PDU_ENTRY(10U), SECOC_DEFAULT_PDU_ENTRY(11U),
    SECOC_DEFAULT_PDU_ENTRY(12U), SECOC_DEFAULT_PDU_ENTRY(13U),
    SECOC_DEFAULT_PDU_ENTRY(14U), SECOC_DEFAULT_PDU_ENTRY(15U)
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static SecOC_PduConfigType SecOC_PduConfigTable[BSW_CFG_SECOC_MAX_PDU];
static SecOC_PduStateType SecOC_State[BSW_CFG_SECOC_MAX_PDU];
static SecOC_StatisticsType SecOC_Statistics;
static uint8 SecOC_TxBuffer[BSW_CFG_SECOC_MAX_PDU][SECOC_MAX_PDU_LEN];
static uint8 SecOC_RxBuffer[SECOC_MAX_PDU_LEN];
static uint8 SecOC_MacInput[SECOC_MAX_PDU_LEN];
static uint32 SecOC_AuthFailureCount;
static uint32 SecOC_ReplayCount;
static boolean SecOC_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  按大端写入可变长度新鲜度值（1/2/4 字节）。
 */
static void SecOC_WriteFreshness(uint8 *dst, uint32 value, uint8 len)
{
    if (len == 1U) {
        dst[0] = (uint8)value;
    } else if (len == 2U) {
        dst[0] = (uint8)(value >> 8U);
        dst[1] = (uint8)value;
    } else {
        dst[0] = (uint8)(value >> 24U);
        dst[1] = (uint8)(value >> 16U);
        dst[2] = (uint8)(value >> 8U);
        dst[3] = (uint8)value;
    }
}

/**
 * @brief  按大端读取可变长度新鲜度值（1/2/4 字节）。
 */
static uint32 SecOC_ReadFreshness(const uint8 *src, uint8 len)
{
    if (len == 1U) {
        return (uint32)src[0];
    }
    if (len == 2U) {
        return ((uint32)src[0] << 8U) | (uint32)src[1];
    }
    return ((uint32)src[0] << 24U) |
           ((uint32)src[1] << 16U) |
           ((uint32)src[2] << 8U) |
           (uint32)src[3];
}

/**
 * @brief  常数时间比较 MAC，用于截断 MAC 校验。
 */
static boolean SecOC_CompareMac(const uint8 *computed, const uint8 *received,
                                uint8 len)
{
    uint8 diff = 0U;
    uint8 i;

    for (i = 0U; i < len; ++i) {
        diff = (uint8)(diff | (uint8)(computed[i] ^ received[i]));
    }
    return (diff == 0U) ? TRUE : FALSE;
}

/**
 * @brief  安全 PDU 标识合法性检查。
 */
static boolean SecOC_IsValidPdu(PduIdType pduId)
{
    return (pduId < (PduIdType)BSW_CFG_SECOC_MAX_PDU) ? TRUE : FALSE;
}

/**
 * @brief  检查 PDU 配置字段合法性（长度/偏移/服务/新鲜度 ID）。
 */
static boolean SecOC_IsValidConfig(const SecOC_PduConfigType *pCfg)
{
    uint16 trailerLen;
    uint16 freshEnd;
    uint16 macEnd;

    if (pCfg == NULL_PTR) {
        return FALSE;
    }
    if ((pCfg->freshLen != 1U) && (pCfg->freshLen != 2U) &&
        (pCfg->freshLen != 4U)) {
        return FALSE;
    }
    if ((pCfg->macLen != 4U) && (pCfg->macLen != 8U) &&
        (pCfg->macLen != 16U)) {
        return FALSE;
    }
    trailerLen = (uint16)((uint16)pCfg->freshLen + (uint16)pCfg->macLen);
    if (trailerLen > SECOC_MAX_PDU_LEN) {
        return FALSE;
    }
    freshEnd = (uint16)((uint16)pCfg->freshOffset + (uint16)pCfg->freshLen);
    macEnd = (uint16)((uint16)pCfg->macOffset + (uint16)pCfg->macLen);
    if ((freshEnd > trailerLen) || (macEnd > trailerLen)) {
        return FALSE;
    }
    if (((uint16)pCfg->freshOffset < macEnd) &&
        ((uint16)pCfg->macOffset < freshEnd)) {
        return FALSE; /* MAC 与新鲜度区域重叠。 */
    }
    if ((uint32)pCfg->macServiceId >= (uint32)CSM_SERVICE_MAX_NUM) {
        return FALSE;
    }
    if ((uint32)pCfg->freshnessPduId >= (uint32)FVM_NUM_PDU) {
        return FALSE;
    }
    return TRUE;
}

/**
 * @brief  构造 MAC 输入（载荷 + 规范大端新鲜度）。
 */
static void SecOC_BuildMacInput(uint8 *dst, const uint8 *payload,
                                uint32 payloadLen, uint32 freshness,
                                uint8 freshLen)
{
    uint32 i;

    for (i = 0U; i < payloadLen; ++i) {
        dst[i] = payload[i];
    }
    SecOC_WriteFreshness(&dst[payloadLen], freshness, freshLen);
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void SecOC_Init(void)
{
    uint16 i;
    uint16 j;

    for (i = 0U; i < (uint16)BSW_CFG_SECOC_MAX_PDU; ++i) {
        SecOC_PduConfigTable[i] = SecOC_DefaultPduConfig[i];
        SecOC_State[i].verifyStatus = E_NOT_OK;
        SecOC_State[i].verifyHold = 0U;
        SecOC_State[i].authFailures = 0U;
        for (j = 0U; j < SECOC_MAX_PDU_LEN; ++j) {
            SecOC_TxBuffer[i][j] = 0U;
        }
    }
    for (j = 0U; j < SECOC_MAX_PDU_LEN; ++j) {
        SecOC_RxBuffer[j] = 0U;
        SecOC_MacInput[j] = 0U;
    }
    SecOC_Statistics.TxRequests = 0U;
    SecOC_Statistics.TxSuccess = 0U;
    SecOC_Statistics.TxFailures = 0U;
    SecOC_Statistics.RxRequests = 0U;
    SecOC_Statistics.RxAccepted = 0U;
    SecOC_Statistics.MacFailures = 0U;
    SecOC_Statistics.FreshFailures = 0U;
    SecOC_AuthFailureCount = 0U;
    SecOC_ReplayCount = 0U;
    SecOC_Initialized = TRUE;
}

void SecOC_DeInit(void)
{
    uint16 i;

    for (i = 0U; i < (uint16)BSW_CFG_SECOC_MAX_PDU; ++i) {
        SecOC_State[i].verifyStatus = E_NOT_OK;
        SecOC_State[i].verifyHold = 0U;
        SecOC_State[i].authFailures = 0U;
    }
    SecOC_Initialized = FALSE;
}

void SecOC_MainFunction(void)
{
    uint16 i;

    if (SecOC_Initialized == FALSE) {
        return;
    }

    for (i = 0U; i < (uint16)BSW_CFG_SECOC_MAX_PDU; ++i) {
        if (SecOC_State[i].verifyStatus == E_OK) {
            ++SecOC_State[i].verifyHold;
            if (SecOC_State[i].verifyHold >= SECOC_VERIFY_HOLD_CYCLES) {
                SecOC_State[i].verifyStatus = E_NOT_OK;
                SecOC_State[i].verifyHold = 0U;
            }
        }
    }
}

Std_ReturnType SecOC_Transmit(PduIdType SecOCPduId,
                              const PduInfoType *PduInfoPtr)
{
    const SecOC_PduConfigType *config;
    PduInfoType txInfo;
    uint8 mac[SECOC_FULL_MAC_LEN];
    uint32 freshness = 0U;
    uint32 payloadLen;
    uint32 overhead;
    uint32 i;
    uint8 *buffer;
    Std_ReturnType result;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (SecOC_IsValidPdu(SecOCPduId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (SecOC_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    config = &SecOC_PduConfigTable[SecOCPduId];
    if ((config->txEnabled == FALSE) || (SecOC_IsValidConfig(config) == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_TRANSMIT,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    overhead = (uint32)config->freshLen + (uint32)config->macLen;
    if ((PduInfoPtr->SduLength == 0U) ||
        ((uint32)PduInfoPtr->SduLength > ((uint32)SECOC_MAX_PDU_LEN - overhead))) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    payloadLen = (uint32)PduInfoPtr->SduLength;
    ++SecOC_Statistics.TxRequests;

    buffer = SecOC_TxBuffer[SecOCPduId];
    for (i = 0U; i < payloadLen; ++i) {
        buffer[i] = PduInfoPtr->SduDataPtr[i];
    }
    for (i = 0U; i < overhead; ++i) {
        buffer[payloadLen + i] = 0U;
    }

    if (Fvm_GetAndIncrement((uint32)config->freshnessPduId, &freshness) != E_OK) {
        ++SecOC_Statistics.TxFailures;
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_TRANSMIT,
                       BSW_E_INTERNAL);
        (void)IdsM_ReportEvent(SECOC_EVENT_TX_FAILURE,
                               IDSM_SEVERITY_WARNING);
        return E_NOT_OK;
    }
    if (config->freshLen == 1U) {
        freshness &= 0xFFUL;
    } else if (config->freshLen == 2U) {
        freshness &= 0xFFFFUL;
    }
    SecOC_WriteFreshness(&buffer[payloadLen + config->freshOffset],
                         freshness, config->freshLen);
    SecOC_BuildMacInput(SecOC_MacInput, PduInfoPtr->SduDataPtr, payloadLen,
                        freshness, config->freshLen);

    for (i = 0U; i < SECOC_FULL_MAC_LEN; ++i) {
        mac[i] = 0U;
    }
    result = Csm_SecOcGenerateMac(config->macServiceId, SecOC_MacInput,
                                  (uint16)(payloadLen + config->freshLen),
                                  mac);
    if (result != E_OK) {
        ++SecOC_Statistics.TxFailures;
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_TRANSMIT,
                       BSW_E_INTERNAL);
        (void)IdsM_ReportEvent(SECOC_EVENT_TX_FAILURE,
                               IDSM_SEVERITY_WARNING);
        return E_NOT_OK;
    }
    for (i = 0U; i < (uint32)config->macLen; ++i) {
        buffer[payloadLen + config->macOffset + i] = mac[i];
    }

    txInfo.SduDataPtr = buffer;
    txInfo.SduMetaDataPtr = NULL_PTR;
    txInfo.SduLength = (PduLengthType)(payloadLen + overhead);

    result = PduR_SecOCTransmit(SECOC_TX_PDU_ID, &txInfo);
    if (result == E_OK) {
        ++SecOC_Statistics.TxSuccess;
    } else {
        ++SecOC_Statistics.TxFailures;
        (void)IdsM_ReportEvent(SECOC_EVENT_TX_FAILURE,
                               IDSM_SEVERITY_WARNING);
    }
    return result;
}

void SecOC_RxIndication(PduIdType SecOCPduId, const PduInfoType *PduInfoPtr)
{
    const SecOC_PduConfigType *config;
    SecOC_PduStateType *state;
    PduInfoType forwardInfo;
    Fvm_CheckResultType freshnessResult = FVM_CHECK_DISABLED;
    uint8 mac[SECOC_FULL_MAC_LEN] = { 0U };
    uint32 payloadLen;
    uint32 overhead;
    uint32 freshness;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (SecOC_IsValidPdu(SecOCPduId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_RX_INDICATION,
                       BSW_E_PARAM_ID);
        return;
    }
    if (SecOC_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_RX_INDICATION,
                       BSW_E_PARAM_UNINIT);
        return;
    }

    config = &SecOC_PduConfigTable[SecOCPduId];
    if (SecOC_IsValidConfig(config) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_RX_INDICATION,
                       BSW_E_PARAM_CONFIG);
        return;
    }
    if (config->rxEnabled == FALSE) {
        return;
    }
    overhead = (uint32)config->freshLen + (uint32)config->macLen;
    if (((uint32)PduInfoPtr->SduLength < overhead) ||
        (PduInfoPtr->SduLength > SECOC_MAX_PDU_LEN)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_RX_INDICATION,
                       BSW_E_PARAM_LENGTH);
        return;
    }
    payloadLen = (uint32)PduInfoPtr->SduLength - overhead;
    ++SecOC_Statistics.RxRequests;

    state = &SecOC_State[SecOCPduId];
    freshness = SecOC_ReadFreshness(&PduInfoPtr->SduDataPtr[payloadLen +
                                                           config->freshOffset],
                                    config->freshLen);
    SecOC_BuildMacInput(SecOC_RxBuffer, PduInfoPtr->SduDataPtr, payloadLen,
                        freshness, config->freshLen);

    if (Csm_SecOcGenerateMac(config->macServiceId, SecOC_RxBuffer,
                             (uint16)(payloadLen + config->freshLen),
                             mac) != E_OK) {
        state->verifyStatus = E_NOT_OK;
        state->verifyHold = 0U;
        return;
    }

    if (SecOC_CompareMac(mac,
                         &PduInfoPtr->SduDataPtr[payloadLen + config->macOffset],
                         config->macLen) == FALSE) {
        state->verifyStatus = E_NOT_OK;
        state->verifyHold = 0U;
        ++state->authFailures;
        ++SecOC_AuthFailureCount;
        ++SecOC_Statistics.MacFailures;
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_RX_INDICATION,
                       BSW_E_INTERNAL);
        (void)IdsM_ReportEvent(SECOC_EVENT_MAC_FAILURE,
                               IDSM_SEVERITY_MAJOR);
        return;
    }

    if (Fvm_CheckFreshnessValueEx(config->freshnessPduId, freshness,
                                  config->maxFreshGap,
                                  &freshnessResult) != E_OK) {
        state->verifyStatus = E_NOT_OK;
        state->verifyHold = 0U;
        ++SecOC_ReplayCount;
        ++SecOC_Statistics.FreshFailures;
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_RX_INDICATION,
                       BSW_E_INTERNAL);
        (void)IdsM_ReportEvent(SECOC_EVENT_REPLAY, IDSM_SEVERITY_MAJOR);
        return;
    }

    forwardInfo.SduDataPtr = SecOC_RxBuffer;
    forwardInfo.SduMetaDataPtr = NULL_PTR;
    forwardInfo.SduLength = (PduLengthType)payloadLen;
    Com_RxIndication(config->rxPduId, &forwardInfo);

    state->verifyStatus = E_OK;
    state->verifyHold = 0U;
    ++SecOC_Statistics.RxAccepted;
}

Std_ReturnType SecOC_VerifyStatus(PduIdType SecOCPduId)
{
    if (SecOC_IsValidPdu(SecOCPduId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_VERIFY_STATUS,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (SecOC_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_VERIFY_STATUS,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    return SecOC_State[SecOCPduId].verifyStatus;
}

uint32 SecOC_GetAuthFailureCount(void)
{
    return SecOC_AuthFailureCount;
}

uint32 SecOC_GetReplayCount(void)
{
    return SecOC_ReplayCount;
}

Std_ReturnType SecOC_GetStatistics(SecOC_StatisticsType *pStatistics)
{
    if (pStatistics == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_GET_STATISTICS,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (SecOC_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_GET_STATISTICS,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pStatistics = SecOC_Statistics;
    return E_OK;
}

Std_ReturnType SecOC_SetPduConfig(PduIdType SecOCPduId,
                                  const SecOC_PduConfigType *pConfig)
{
    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_SET_PDU_CONFIG,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (SecOC_IsValidPdu(SecOCPduId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_SET_PDU_CONFIG,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (SecOC_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_SET_PDU_CONFIG,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (SecOC_IsValidConfig(pConfig) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_SET_PDU_CONFIG,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    SecOC_PduConfigTable[SecOCPduId] = *pConfig;
    return E_OK;
}

Std_ReturnType SecOC_GetPduConfig(PduIdType SecOCPduId,
                                  SecOC_PduConfigType *pConfig)
{
    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_GET_PDU_CONFIG,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (SecOC_IsValidPdu(SecOCPduId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_GET_PDU_CONFIG,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (SecOC_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_GET_PDU_CONFIG,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pConfig = SecOC_PduConfigTable[SecOCPduId];
    return E_OK;
}

void SecOC_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }

    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_SECOC;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
