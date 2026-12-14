/**
 * @file    LinTp.c
 * @brief   LinTp 实现：单帧/首帧/连续帧拆分与重组。
 */

#include "LinTp.h"
#include "LinIf.h"
#include "Det.h"

#define LINTP_FRAME_LENGTH      ((uint8)8U)
#define LINTP_PAD_BYTE          ((uint8)0xFFU)

typedef struct LinTp_TxContextType_tag {
    uint8     data[LINTP_MAX_SDU];
    uint16    length;
    uint16    offset;
    uint8     sequenceNumber;
    boolean   active;
    PduIdType pduId;
} LinTp_TxContextType;

typedef struct LinTp_RxContextType_tag {
    uint8   data[LINTP_MAX_SDU];
    uint16  length;
    uint16  received;
    uint8   expectedSequence;
    boolean active;
    boolean complete;
} LinTp_RxContextType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static LinTp_TxContextType LinTp_TxContexts[LINTP_NUM_CHANNELS];
static LinTp_RxContextType LinTp_RxContexts[LINTP_NUM_CHANNELS];
static boolean LinTp_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  由 PDU 号得到通道号。
 */
static uint8 LinTp_ChannelOf(PduIdType pduId)
{
    return (uint8)(pduId % LINTP_NUM_CHANNELS);
}

/**
 * @brief  通过 LinIf 发送一个 8 字节 LIN 帧。
 */
static Std_ReturnType LinTp_SendFrame(uint8 channel, const uint8 *frame)
{
    PduInfoType info;

    info.SduDataPtr = (uint8 *)frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)LINTP_FRAME_LENGTH;
    return LinIf_Transmit((PduIdType)(LINTP_LINIF_PDU_BASE +
                                      (PduIdType)channel),
                          &info);
}

void LinTp_Init(void)
{
    uint8 ch;

    for (ch = 0U; ch < LINTP_NUM_CHANNELS; ++ch) {
        LinTp_TxContexts[ch].length = 0U;
        LinTp_TxContexts[ch].offset = 0U;
        LinTp_TxContexts[ch].sequenceNumber = 1U;
        LinTp_TxContexts[ch].active = FALSE;
        LinTp_TxContexts[ch].pduId = 0U;
        LinTp_RxContexts[ch].length = 0U;
        LinTp_RxContexts[ch].received = 0U;
        LinTp_RxContexts[ch].expectedSequence = 1U;
        LinTp_RxContexts[ch].active = FALSE;
        LinTp_RxContexts[ch].complete = FALSE;
    }
    LinTp_Initialized = TRUE;
}

void LinTp_MainFunction(void)
{
    uint8 ch;

    if (LinTp_Initialized == FALSE) {
        return;
    }

    for (ch = 0U; ch < LINTP_NUM_CHANNELS; ++ch) {
        LinTp_TxContextType *tx = &LinTp_TxContexts[ch];
        uint8 frame[LINTP_FRAME_LENGTH];
        uint16 remaining;
        uint16 i;

        if (tx->active == FALSE) {
            continue;
        }

        remaining = (uint16)(tx->length - tx->offset);
        if (remaining == 0U) {
            tx->active = FALSE;
            continue;
        }

        frame[0] = (uint8)(LINTP_PCI_CF | (tx->sequenceNumber & 0x0FU));
        for (i = 0U; i < LINTP_CF_DATA; ++i) {
            frame[i + 1U] = (i < remaining) ? tx->data[tx->offset + i]
                                            : LINTP_PAD_BYTE;
        }

        if (LinTp_SendFrame(ch, frame) == E_OK) {
            tx->sequenceNumber = (uint8)((tx->sequenceNumber + 1U) & 0x0FU);
            tx->offset = (uint16)(tx->offset +
                                  ((remaining > LINTP_CF_DATA)
                                       ? LINTP_CF_DATA
                                       : remaining));
            if (tx->offset >= tx->length) {
                tx->active = FALSE;
            }
        }
    }
}

Std_ReturnType LinTp_Transmit(PduIdType TxPduId,
                              const PduInfoType *PduInfoPtr)
{
    LinTp_TxContextType *tx;
    uint8 frame[LINTP_FRAME_LENGTH];
    Std_ReturnType result;
    uint16 length;
    uint16 i;
    uint8 ch;

    if ((LinTp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINTP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    length = PduInfoPtr->SduLength;
    if ((length == 0U) || (length > LINTP_MAX_SDU)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINTP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    ch = LinTp_ChannelOf(TxPduId);
    tx = &LinTp_TxContexts[ch];
    if (tx->active == TRUE) {
        return E_NOT_OK;
    }

    if (length <= (uint16)LINTP_SF_MAX_DATA) {
        frame[0] = (uint8)(LINTP_PCI_SF | (uint8)length);
        for (i = 0U; i < length; ++i) {
            frame[i + 1U] = PduInfoPtr->SduDataPtr[i];
        }
        for (i = (uint16)(length + 1U); i < (uint16)LINTP_FRAME_LENGTH; ++i) {
            frame[i] = LINTP_PAD_BYTE;
        }
        return LinTp_SendFrame(ch, frame);
    }

    for (i = 0U; i < length; ++i) {
        tx->data[i] = PduInfoPtr->SduDataPtr[i];
    }
    tx->length = length;
    tx->offset = (uint16)LINTP_SF_MAX_DATA;
    tx->sequenceNumber = 1U;
    tx->pduId = TxPduId;

    frame[0] = (uint8)(LINTP_PCI_FF | (uint8)((length >> 8U) & 0x0FU));
    frame[1] = (uint8)(length & 0xFFU);
    for (i = 0U; i < (uint16)LINTP_SF_MAX_DATA; ++i) {
        frame[i + 2U] = tx->data[i];
    }

    result = LinTp_SendFrame(ch, frame);
    if (result == E_OK) {
        tx->active = TRUE;
    }
    return result;
}

void LinTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    LinTp_RxContextType *rx;
    uint8 pci;
    uint16 total;
    uint16 i;
    uint8 ch;

    if ((LinTp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < 2U)) {
        return;
    }

    ch = LinTp_ChannelOf(RxPduId);
    rx = &LinTp_RxContexts[ch];
    pci = (uint8)(PduInfoPtr->SduDataPtr[0] & 0xF0U);

    switch (pci) {
    case LINTP_PCI_SF:
        total = (uint16)(PduInfoPtr->SduDataPtr[0] & 0x0FU);
        if ((total == 0U) || (total > (uint16)LINTP_SF_MAX_DATA) ||
            (total > (uint16)(PduInfoPtr->SduLength - 1U))) {
            BSW_DET_REPORT(BSW_MODULE_ID_LINTP, BSW_API_RX_INDICATION,
                           BSW_E_PARAM_LENGTH);
            return;
        }
        for (i = 0U; i < total; ++i) {
            rx->data[i] = PduInfoPtr->SduDataPtr[i + 1U];
        }
        rx->length = total;
        rx->received = total;
        rx->active = FALSE;
        rx->complete = TRUE;
        break;

    case LINTP_PCI_FF:
        total = (uint16)(((uint16)(PduInfoPtr->SduDataPtr[0] & 0x0FU) << 8U) |
                         (uint16)PduInfoPtr->SduDataPtr[1]);
        if ((total <= (uint16)LINTP_SF_MAX_DATA) ||
            (total > LINTP_MAX_SDU)) {
            BSW_DET_REPORT(BSW_MODULE_ID_LINTP, BSW_API_RX_INDICATION,
                           BSW_E_PARAM_LENGTH);
            return;
        }
        rx->length = total;
        rx->received = 0U;
        rx->expectedSequence = 1U;
        rx->complete = FALSE;
        for (i = 2U; (i < PduInfoPtr->SduLength) && (rx->received < rx->length);
             ++i) {
            rx->data[rx->received] = PduInfoPtr->SduDataPtr[i];
            ++rx->received;
        }
        rx->active = TRUE;
        break;

    case LINTP_PCI_CF:
        if (rx->active == FALSE) {
            return;
        }
        if ((uint8)(PduInfoPtr->SduDataPtr[0] & 0x0FU) !=
            rx->expectedSequence) {
            BSW_DET_REPORT(BSW_MODULE_ID_LINTP, BSW_API_RX_INDICATION,
                           BSW_E_INTERNAL);
            rx->active = FALSE;
            return;
        }
        rx->expectedSequence =
            (uint8)((rx->expectedSequence + 1U) & 0x0FU);
        for (i = 1U; (i < PduInfoPtr->SduLength) && (rx->received < rx->length);
             ++i) {
            rx->data[rx->received] = PduInfoPtr->SduDataPtr[i];
            ++rx->received;
        }
        if (rx->received >= rx->length) {
            rx->active = FALSE;
            rx->complete = TRUE;
        }
        break;

    default:
        break;
    }
}

void LinTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    uint8 ch;

    if (LinTp_Initialized == FALSE) {
        return;
    }

    ch = LinTp_ChannelOf(TxPduId);
    if ((result != E_OK) && (LinTp_TxContexts[ch].active == TRUE) &&
        (LinTp_TxContexts[ch].pduId == TxPduId)) {
        LinTp_TxContexts[ch].active = FALSE;
        BSW_DET_REPORT(BSW_MODULE_ID_LINTP, BSW_API_TX_CONFIRMATION,
                       BSW_E_INTERNAL);
    }
}

Std_ReturnType LinTp_GetRxData(uint8 channel, uint8 *data, uint16 *length)
{
    LinTp_RxContextType *rx;
    uint16 i;

    if ((channel >= LINTP_NUM_CHANNELS) || (data == NULL_PTR) ||
        (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINTP, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    rx = &LinTp_RxContexts[channel];
    if (rx->complete == FALSE) {
        return E_NOT_OK;
    }

    for (i = 0U; i < rx->length; ++i) {
        data[i] = rx->data[i];
    }
    *length = rx->length;
    rx->complete = FALSE;
    return E_OK;
}

void LinTp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINTP, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_LINTP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
