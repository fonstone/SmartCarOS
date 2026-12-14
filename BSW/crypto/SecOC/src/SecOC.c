/**
 * @file    SecOC.c
 * @brief   SecOC 瀹炵幇锛氬彂閫侀檮鍔犳柊椴滃害/MAC锛屾帴鏀堕獙绛?+ 鎶楅噸鏀?+ 涓婇€?Com銆? */

#include "SecOC.h"
#include "Fvm.h"
#include "Csm.h"
#include "IdsM.h"
#include "PduR.h"
#include "Det.h"

/* 鍙緷璧?Com 鐨勬帴鏀舵寚绀哄師鍨嬶紝閬垮厤鎶婃暣涓?Com 澶存枃浠跺紩鍏ュ畨鍏ㄦā鍧椼€?*/
extern void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/** @brief 瀹夊叏甯у彂閫佹墍浣跨敤鐨?PduR 璺敱锛堣矾鐢辫〃锛歅DU 10 鈫?CanIf锛夈€?*/
#define SECOC_TX_PDU_ID             ((PduIdType)10U)
/** @brief 鏍￠獙缁撴灉淇濇寔鐨勪富鍑芥暟鍛ㄦ湡鏁般€?*/
#define SECOC_VERIFY_HOLD_CYCLES    ((uint8)5U)
/** @brief MAC 璁＄畻浣跨敤鐨?CSM 浣滀笟鍙枫€?*/
#define SECOC_MAC_JOB_ID            ((uint32)0U)
/** @brief 榛樿瀵嗛挜鏍囪瘑銆?*/
#define SECOC_MAC_KEY_ID            ((uint32)1U)
/** @brief 瀹屾暣 AES-CMAC 闀垮害锛堝瓧鑺傦級锛屽悗缁埅鏂负 SECOC_MAC_LEN銆?*/
#define SECOC_FULL_MAC_LEN          ((uint8)16U)

/*==============================================================================
 * 鍐呴儴绫诲瀷
 *============================================================================*/

/** @brief 鍗曚釜瀹夊叏 PDU 鐨勮矾鐢遍厤缃€?*/
typedef struct SecOC_PduConfigType_tag {
    PduIdType rxPduId;          /**< 涓婇€?Com 鐨?PDU銆?*/
    uint16    freshnessPduId;   /**< Fvm 鏂伴矞搴?PDU銆?*/
    uint32    macJobId;         /**< CSM 浣滀笟鍙枫€?*/
    uint32    keyId;            /**< 瀵嗛挜鏍囪瘑銆?*/
} SecOC_PduConfigType;

/** @brief 鍗曚釜瀹夊叏 PDU 鐨勮繍琛屾椂鐘舵€併€?*/
typedef struct SecOC_PduStateType_tag {
    Std_ReturnType verifyStatus;
    uint8          verifyHold;
    uint32         authFailures;
} SecOC_PduStateType;

/*==============================================================================
 * 閰嶇疆琛? *============================================================================*/
#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/**
 * 姣忎釜瀹夊叏 PDU 鐨勮矾鐢卞弬鏁般€傚綋鍓嶅弬鑰冭矾鐢卞彧閰嶇疆浜嗕竴鏉″畨鍏ㄥ彂閫侀€氶亾
 * 锛圥duR PDU 10 鈫?CanIf锛夛紝鍥犳鏂伴矞搴︽寜 SecOC PDU 鐙珛缁存姢銆? */
static const SecOC_PduConfigType SecOC_PduConfig[BSW_CFG_SECOC_MAX_PDU] = {
    { 0U,  0U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 1U,  1U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 2U,  2U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 3U,  3U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 4U,  4U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 5U,  5U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 6U,  6U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 7U,  7U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 8U,  8U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 9U,  9U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 10U, 10U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 11U, 11U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 12U, 12U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 13U, 13U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 14U, 14U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID },
    { 15U, 15U, SECOC_MAC_JOB_ID, SECOC_MAC_KEY_ID }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

/* 閰嶇疆琛ㄨ鏁板繀椤讳笌 BSW_CFG_SECOC_MAX_PDU 涓€鑷淬€?*/
typedef char SecOC_ConfigSizeCheck
    [(sizeof(SecOC_PduConfig) / sizeof(SecOC_PduConfig[0]) ==
      (size_t)BSW_CFG_SECOC_MAX_PDU) ? 1 : -1];

/*==============================================================================
 * 鍐呴儴鐘舵€? *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static SecOC_PduStateType SecOC_State[BSW_CFG_SECOC_MAX_PDU];
static uint8 SecOC_TxBuffer[BSW_CFG_SECOC_MAX_PDU][SECOC_MAX_PDU_LEN];
static uint8 SecOC_RxBuffer[SECOC_MAX_PDU_LEN];
static uint32 SecOC_AuthFailureCount;
static uint32 SecOC_ReplayCount;
static boolean SecOC_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 鍐呴儴鍑芥暟
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  鎸夊ぇ绔啓鍏?32 浣嶆柊椴滃害鍊笺€? */
static void SecOC_WriteU32(uint8 *dst, uint32 value)
{
    dst[0] = (uint8)(value >> 24U);
    dst[1] = (uint8)(value >> 16U);
    dst[2] = (uint8)(value >> 8U);
    dst[3] = (uint8)value;
}

/**
 * @brief  鎸夊ぇ绔鍙?32 浣嶆柊椴滃害鍊笺€? */
static uint32 SecOC_ReadU32(const uint8 *src)
{
    return ((uint32)src[0] << 24U) |
           ((uint32)src[1] << 16U) |
           ((uint32)src[2] << 8U) |
           ((uint32)src[3]);
}

/**
 * @brief  甯告暟鏃堕棿姣旇緝锛岀敤浜庢埅鏂?MAC 鏍￠獙銆? */
static boolean SecOC_CompareMac(const uint8 *computed, const uint8 *received)
{
    uint8 diff = 0U;
    uint8 i;

    for (i = 0U; i < SECOC_MAC_LEN; ++i) {
        diff = (uint8)(diff | (uint8)(computed[i] ^ received[i]));
    }
    return (diff == 0U) ? TRUE : FALSE;
}

/**
 * @brief  瀹夊叏 PDU 鏍囪瘑鍚堟硶鎬ф鏌ャ€? */
static boolean SecOC_IsValidPdu(PduIdType pduId)
{
    return (pduId < (PduIdType)BSW_CFG_SECOC_MAX_PDU) ? TRUE : FALSE;
}

/*==============================================================================
 * 鍏紑鎺ュ彛
 *============================================================================*/

void SecOC_Init(void)
{
    uint16 i;

    for (i = 0U; i < (uint16)BSW_CFG_SECOC_MAX_PDU; ++i) {
        SecOC_State[i].verifyStatus = E_NOT_OK;
        SecOC_State[i].verifyHold = 0U;
        SecOC_State[i].authFailures = 0U;
    }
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
    uint32 macLength = SECOC_FULL_MAC_LEN;
    uint32 freshness = 0U;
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
    if ((PduInfoPtr->SduLength == 0U) ||
        (PduInfoPtr->SduLength >
         (PduLengthType)(SECOC_MAX_PDU_LEN - SECOC_OVERHEAD_LEN))) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    config = &SecOC_PduConfig[SecOCPduId];
    buffer = SecOC_TxBuffer[SecOCPduId];

    for (i = 0U; i < (uint32)PduInfoPtr->SduLength; ++i) {
        buffer[i] = PduInfoPtr->SduDataPtr[i];
    }

    (void)Fvm_GetFreshnessValue(config->freshnessPduId, &freshness);
    SecOC_WriteU32(&buffer[PduInfoPtr->SduLength], freshness);

    macLength = SECOC_FULL_MAC_LEN;
    result = Csm_MacGenerate(config->macJobId, config->keyId, buffer,
                             (uint32)PduInfoPtr->SduLength + SECOC_FRESHNESS_LEN,
                             mac, &macLength);
    if (result != E_OK) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_TRANSMIT, BSW_E_INTERNAL);
        (void)IdsM_ReportEvent(SECOC_EVENT_TX_FAILURE, IDSM_SEVERITY_WARNING);
        return E_NOT_OK;
    }

    for (i = 0U; i < (uint32)SECOC_MAC_LEN; ++i) {
        buffer[PduInfoPtr->SduLength + SECOC_FRESHNESS_LEN + i] = mac[i];
    }

    txInfo.SduDataPtr = buffer;
    txInfo.SduMetaDataPtr = NULL_PTR;
    txInfo.SduLength = (PduLengthType)(PduInfoPtr->SduLength +
                                       SECOC_OVERHEAD_LEN);

    result = PduR_SecOCTransmit(SECOC_TX_PDU_ID, &txInfo);
    if (result == E_OK) {
        (void)Fvm_SyncFreshnessValue(config->freshnessPduId);
    } else {
        (void)IdsM_ReportEvent(SECOC_EVENT_TX_FAILURE, IDSM_SEVERITY_WARNING);
    }
    return result;
}

void SecOC_RxIndication(PduIdType SecOCPduId, const PduInfoType *PduInfoPtr)
{
    const SecOC_PduConfigType *config;
    SecOC_PduStateType *state;
    PduInfoType forwardInfo;
    Fvm_CheckResultType freshnessResult = FVM_CHECK_DISABLED;
    uint8 mac[SECOC_FULL_MAC_LEN];
    uint32 macLength = SECOC_FULL_MAC_LEN;
    uint32 payloadLength;
    uint32 freshness;
    uint32 i;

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
    if ((PduInfoPtr->SduLength < SECOC_OVERHEAD_LEN) ||
        (PduInfoPtr->SduLength > SECOC_MAX_PDU_LEN)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SECOC, SECOC_API_RX_INDICATION,
                       BSW_E_PARAM_LENGTH);
        return;
    }

    config = &SecOC_PduConfig[SecOCPduId];
    state = &SecOC_State[SecOCPduId];
    payloadLength = (uint32)PduInfoPtr->SduLength - SECOC_OVERHEAD_LEN;

    /* 鏋勯€?MAC 杈撳叆锛氳浇鑽?+ 鏂伴矞搴︺€?*/
    for (i = 0U; i < payloadLength; ++i) {
        SecOC_RxBuffer[i] = PduInfoPtr->SduDataPtr[i];
    }
    for (i = 0U; i < (uint32)SECOC_FRESHNESS_LEN; ++i) {
        SecOC_RxBuffer[payloadLength + i] =
            PduInfoPtr->SduDataPtr[payloadLength + i];
    }
    freshness = SecOC_ReadU32(&PduInfoPtr->SduDataPtr[payloadLength]);

    macLength = SECOC_FULL_MAC_LEN;
    if (Csm_MacGenerate(config->macJobId, config->keyId, SecOC_RxBuffer,
                        payloadLength + SECOC_FRESHNESS_LEN, mac,
                        &macLength) != E_OK) {
        state->verifyStatus = E_NOT_OK;
        return;
    }

    if (SecOC_CompareMac(mac, &PduInfoPtr->SduDataPtr[payloadLength +
                                                      SECOC_FRESHNESS_LEN]) ==
        FALSE) {
        state->verifyStatus = E_NOT_OK;
        state->authFailures++;
        SecOC_AuthFailureCount++;
        (void)IdsM_ReportEvent(SECOC_EVENT_MAC_FAILURE, IDSM_SEVERITY_MAJOR);
        return;
    }

    if (Fvm_CheckFreshnessValue(config->freshnessPduId, freshness,
                                &freshnessResult) != E_OK) {
        state->verifyStatus = E_NOT_OK;
        SecOC_ReplayCount++;
        (void)IdsM_ReportEvent(SECOC_EVENT_REPLAY, IDSM_SEVERITY_MAJOR);
        return;
    }

    forwardInfo.SduDataPtr = SecOC_RxBuffer;
    forwardInfo.SduMetaDataPtr = NULL_PTR;
    forwardInfo.SduLength = (PduLengthType)payloadLength;
    Com_RxIndication(config->rxPduId, &forwardInfo);

    state->verifyStatus = E_OK;
    state->verifyHold = 0U;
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
