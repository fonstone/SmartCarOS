/**
 * @file    LdCom.c
 * @brief   LdCom 实现：分片发送 + 按 PDU 重组。
 */

#include "LdCom.h"
#include "SoAd.h"
#include "Com.h"
#include "Det.h"

/** @brief 片头标志：后续还有分片。 */
#define LDCOM_FLAG_MORE             ((uint8)0x01U)
/** @brief 片头序号掩码（高 4 位）。 */
#define LDCOM_SEQUENCE_SHIFT        ((uint8)4U)
#define LDCOM_SEQUENCE_MASK         ((uint8)0x0FU)

/** @brief 重组上下文。 */
typedef struct LdCom_RxContextType_tag {
    uint8   Buffer[LDCOM_BUFFER_SIZE];
    uint16  Received;
    uint8   NextSequence;
    boolean Active;
} LdCom_RxContextType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static LdCom_RxContextType LdCom_RxContext[LDCOM_NUM_PDU];
static uint8 LdCom_TxFrame[LDCOM_FRAME_SIZE];
static boolean LdCom_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  复位一个重组上下文。
 */
static void LdCom_ResetContext(LdCom_RxContextType *context)
{
    context->Received = 0U;
    context->NextSequence = 0U;
    context->Active = FALSE;
}

void LdCom_Init(void)
{
    PduIdType pduId;

    SoAd_Init();

    for (pduId = 0U; pduId < LDCOM_NUM_PDU; ++pduId) {
        LdCom_ResetContext(&LdCom_RxContext[pduId]);
    }
    LdCom_Initialized = TRUE;
}

Std_ReturnType LdCom_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    PduInfoType fragmentInfo;
    uint16 offset;
    uint16 chunk;
    uint16 i;
    uint8 sequence;
    boolean more;

    if (LdCom_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (TxPduId >= LDCOM_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((PduInfoPtr->SduLength == 0U) ||
        (PduInfoPtr->SduLength > LDCOM_BUFFER_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    offset = 0U;
    sequence = 0U;
    while (offset < PduInfoPtr->SduLength) {
        chunk = (uint16)(PduInfoPtr->SduLength - offset);
        if (chunk > LDCOM_MAX_FRAGMENT_PAYLOAD) {
            chunk = LDCOM_MAX_FRAGMENT_PAYLOAD;
        }
        more = ((uint16)(offset + chunk) < PduInfoPtr->SduLength) ? TRUE : FALSE;

        LdCom_TxFrame[0] = (uint8)((uint8)(sequence << LDCOM_SEQUENCE_SHIFT) |
                                   ((more == TRUE) ? LDCOM_FLAG_MORE : 0U));
        LdCom_TxFrame[1] = 0U;
        for (i = 0U; i < chunk; ++i) {
            LdCom_TxFrame[LDCOM_FRAGMENT_HEADER_SIZE + i] =
                PduInfoPtr->SduDataPtr[offset + i];
        }

        fragmentInfo.SduDataPtr = LdCom_TxFrame;
        fragmentInfo.SduMetaDataPtr = NULL_PTR;
        fragmentInfo.SduLength = (PduLengthType)(LDCOM_FRAGMENT_HEADER_SIZE + chunk);

        if (SoAd_Transmit((PduIdType)(LDCOM_SOAD_PDU_BASE + TxPduId),
                          &fragmentInfo) != E_OK) {
            return E_NOT_OK;
        }

        offset = (uint16)(offset + chunk);
        ++sequence;
        if (sequence > LDCOM_SEQUENCE_MASK) {
            /* 消息超过 16 片，配置不支持。 */
            BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
            return E_NOT_OK;
        }
    }
    return E_OK;
}

void LdCom_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    LdCom_RxContextType *context;
    PduInfoType messageInfo;
    const uint8 *frame;
    uint16 payloadLength;
    uint16 i;
    uint8 sequence;
    boolean more;

    if (LdCom_Initialized == FALSE) {
        return;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (RxPduId >= LDCOM_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_RX_INDICATION, BSW_E_PARAM_ID);
        return;
    }
    if ((PduInfoPtr->SduLength < LDCOM_FRAGMENT_HEADER_SIZE) ||
        (PduInfoPtr->SduLength > LDCOM_FRAME_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_RX_INDICATION, BSW_E_PARAM_LENGTH);
        return;
    }

    frame = PduInfoPtr->SduDataPtr;
    payloadLength = (uint16)(PduInfoPtr->SduLength - LDCOM_FRAGMENT_HEADER_SIZE);
    sequence = (uint8)(frame[0] >> LDCOM_SEQUENCE_SHIFT);
    more = ((frame[0] & LDCOM_FLAG_MORE) != 0U) ? TRUE : FALSE;
    context = &LdCom_RxContext[RxPduId];

    if (sequence == 0U) {
        /* 新消息：丢弃可能残留的半包。 */
        context->Received = 0U;
        context->NextSequence = 0U;
        context->Active = TRUE;
    }
    if ((context->Active == FALSE) || (sequence != context->NextSequence)) {
        LdCom_ResetContext(context);
        return;
    }
    if ((uint32)context->Received + (uint32)payloadLength > (uint32)LDCOM_BUFFER_SIZE) {
        LdCom_ResetContext(context);
        return;
    }

    for (i = 0U; i < payloadLength; ++i) {
        context->Buffer[context->Received + i] = frame[LDCOM_FRAGMENT_HEADER_SIZE + i];
    }
    context->Received = (uint16)(context->Received + payloadLength);
    ++context->NextSequence;

    if (more == FALSE) {
        messageInfo.SduDataPtr = context->Buffer;
        messageInfo.SduMetaDataPtr = NULL_PTR;
        messageInfo.SduLength = context->Received;
        Com_RxIndication(RxPduId, &messageInfo);
        LdCom_ResetContext(context);
    }
}

void LdCom_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LDCOM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_LDCOM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
