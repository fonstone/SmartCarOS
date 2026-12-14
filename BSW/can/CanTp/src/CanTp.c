/**
 * @file    CanTp.c
 * @brief   CanTp 实现：单帧/首帧/连续帧/流控帧。
 */

#include "CanTp.h"
#include "CanIf.h"
#include "PduR.h"
#include "Det.h"

#define CANTP_PCI_SF   ((uint8)0x0U)
#define CANTP_PCI_FF   ((uint8)0x1U)
#define CANTP_PCI_CF   ((uint8)0x2U)
#define CANTP_PCI_FC   ((uint8)0x3U)
#define CANTP_MAIN_CYCLES_PER_MS ((uint16)1U)

typedef struct CanTp_TxChannelType_tag {
    uint8    data[CANTP_MAX_SDU];
    uint16   length;
    uint16   offset;
    uint8    sequenceNumber;
    boolean  active;
    PduIdType pduId;
} CanTp_TxChannelType;

typedef struct CanTp_RxChannelType_tag {
    uint8    data[CANTP_MAX_SDU];
    uint16   length;
    uint16   received;
    uint8    sequenceNumber;
    boolean  active;
    PduIdType pduId;
} CanTp_RxChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static CanTp_TxChannelType CanTp_TxChannels[BSW_CFG_CANTP_MAX_CHANNEL];
static CanTp_RxChannelType CanTp_RxChannels[BSW_CFG_CANTP_MAX_CHANNEL];
static boolean CanTp_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/**
 * @brief  取通道号（以 PDU 号对通道数取模）。
 */
static uint8 CanTp_ChannelOf(PduIdType pduId)
{
    return (uint8)(pduId % BSW_CFG_CANTP_MAX_CHANNEL);
}

void CanTp_Init(void)
{
    uint8 ch;

    for (ch = 0U; ch < BSW_CFG_CANTP_MAX_CHANNEL; ++ch) {
        CanTp_TxChannels[ch].active = FALSE;
        CanTp_TxChannels[ch].length = 0U;
        CanTp_TxChannels[ch].offset = 0U;
        CanTp_TxChannels[ch].sequenceNumber = 0U;
        CanTp_RxChannels[ch].active = FALSE;
        CanTp_RxChannels[ch].received = 0U;
        CanTp_RxChannels[ch].length = 0U;
        CanTp_RxChannels[ch].sequenceNumber = 0U;
    }
    CanTp_Initialized = TRUE;
}

void CanTp_DeInit(void)
{
    CanTp_Initialized = FALSE;
}

/**
 * @brief  发送一帧。
 */
static Std_ReturnType CanTp_SendFrame(PduIdType pduId, const uint8 *data, uint8 length)
{
    PduInfoType info;

    info.SduDataPtr = (uint8 *)data;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = length;
    return CanIf_Transmit(pduId, &info);
}

Std_ReturnType CanTp_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 ch = CanTp_ChannelOf(TxPduId);
    CanTp_TxChannelType *tx;
    uint8 frame[8];
    uint16 i;

    if ((CanTp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANTP, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduLength > CANTP_MAX_SDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANTP, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    tx = &CanTp_TxChannels[ch];

    if (PduInfoPtr->SduLength <= 7U) {
        frame[0] = (uint8)PduInfoPtr->SduLength;
        for (i = 0U; i < PduInfoPtr->SduLength; ++i) {
            frame[i + 1U] = PduInfoPtr->SduDataPtr[i];
        }
        return CanTp_SendFrame(TxPduId, frame, (uint8)(PduInfoPtr->SduLength + 1U));
    }

    if (tx->active == TRUE) {
        return E_NOT_OK;
    }

    tx->length = PduInfoPtr->SduLength;
    tx->offset = 0U;
    tx->sequenceNumber = 0U;
    tx->pduId = TxPduId;
    for (i = 0U; i < tx->length; ++i) {
        tx->data[i] = PduInfoPtr->SduDataPtr[i];
    }

    /* 首帧：0x1LLL，低 12 位为长度，随后 6 字节数据。 */
    frame[0] = (uint8)(0x10U | ((tx->length >> 8U) & 0x0FU));
    frame[1] = (uint8)(tx->length & 0xFFU);
    for (i = 0U; i < 6U; ++i) {
        frame[i + 2U] = tx->data[i];
    }
    tx->offset = 6U;
    tx->active = TRUE;

    return CanTp_SendFrame(TxPduId, frame, 8U);
}

void CanTp_MainFunction(void)
{
    uint8 ch;

    if (CanTp_Initialized == FALSE) {
        return;
    }

    for (ch = 0U; ch < BSW_CFG_CANTP_MAX_CHANNEL; ++ch) {
        CanTp_TxChannelType *tx = &CanTp_TxChannels[ch];
        uint8 frame[8];
        uint16 remaining;
        uint16 i;

        if (tx->active == FALSE) {
            continue;
        }

        remaining = (uint16)(tx->length - tx->offset);
        if (remaining == 0U) {
            tx->active = FALSE;
            PduR_CanTpTxConfirmation(tx->pduId, NTFRSLT_OK);
            continue;
        }

        frame[0] = (uint8)(0x20U | (tx->sequenceNumber & 0x0FU));
        tx->sequenceNumber = (uint8)((tx->sequenceNumber + 1U) & 0x0FU);
        for (i = 0U; i < 7U; ++i) {
            frame[i + 1U] = (i < remaining) ? tx->data[tx->offset + i] : 0xAAU;
        }
        tx->offset = (uint16)(tx->offset + ((remaining > 7U) ? 7U : remaining));

        (void)CanTp_SendFrame(ch, frame, 8U);
    }
}

void CanTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 ch = CanTp_ChannelOf(RxPduId);
    CanTp_RxChannelType *rx = &CanTp_RxChannels[ch];
    uint8 pci;
    PduInfoType outInfo;
    uint16 i;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength == 0U) || (CanTp_Initialized == FALSE)) {
        return;
    }

    pci = (uint8)(PduInfoPtr->SduDataPtr[0] >> 4U);

    switch (pci) {
    case CANTP_PCI_SF:
        outInfo.SduDataPtr = &PduInfoPtr->SduDataPtr[1];
        outInfo.SduMetaDataPtr = NULL_PTR;
        outInfo.SduLength = (PduLengthType)(PduInfoPtr->SduDataPtr[0] & 0x0FU);
        if (outInfo.SduLength > (uint16)(PduInfoPtr->SduLength - 1U)) {
            outInfo.SduLength = (PduLengthType)(PduInfoPtr->SduLength - 1U);
        }
        {
            PduLengthType bufferSize = CANTP_MAX_SDU;
            if (PduR_CanTpStartOfReception(RxPduId, &outInfo, outInfo.SduLength,
                                           &bufferSize) == BUFREQ_OK) {
                (void)PduR_CanTpCopyRxData(RxPduId, &outInfo, &bufferSize);
                PduR_CanTpRxIndication(RxPduId, NTFRSLT_OK);
            }
        }
        break;

    case CANTP_PCI_FF:
        rx->length = (uint16)(((uint16)(PduInfoPtr->SduDataPtr[0] & 0x0FU) << 8U) |
                              (uint16)PduInfoPtr->SduDataPtr[1]);
        rx->received = 0U;
        rx->sequenceNumber = 0U;
        rx->pduId = RxPduId;
        if (rx->length > CANTP_MAX_SDU) {
            return;
        }
        {
            PduLengthType bufferSize = CANTP_MAX_SDU;
            if (PduR_CanTpStartOfReception(RxPduId, PduInfoPtr, rx->length,
                                           &bufferSize) != BUFREQ_OK) {
                return;
            }
        }
        for (i = 2U; (i < PduInfoPtr->SduLength) && (rx->received < rx->length); ++i) {
            rx->data[rx->received] = PduInfoPtr->SduDataPtr[i];
            ++rx->received;
        }
        rx->active = TRUE;
        break;

    case CANTP_PCI_CF:
        if (rx->active == FALSE) {
            return;
        }
        for (i = 1U; (i < PduInfoPtr->SduLength) && (rx->received < rx->length); ++i) {
            rx->data[rx->received] = PduInfoPtr->SduDataPtr[i];
            ++rx->received;
        }
        outInfo.SduDataPtr = rx->data;
        outInfo.SduMetaDataPtr = NULL_PTR;
        outInfo.SduLength = rx->received;
        {
            PduLengthType bufferSize = CANTP_MAX_SDU;
            (void)PduR_CanTpCopyRxData(rx->pduId, &outInfo, &bufferSize);
        }
        if (rx->received >= rx->length) {
            rx->active = FALSE;
            PduR_CanTpRxIndication(rx->pduId, NTFRSLT_OK);
        }
        break;

    case CANTP_PCI_FC:
    default:
        break;
    }
}

void CanTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    (void)TxPduId;
    (void)result;
}

void CanTp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANTP, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CANTP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
