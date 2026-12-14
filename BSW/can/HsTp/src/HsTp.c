/**
 * @file    HsTp.c
 * @brief   HsTp 实现：64 字节帧分段与重组 + 弱 HAL。
 */

#include "HsTp.h"
#include "Det.h"

#define HSTP_PAD_BYTE       ((uint8)0xFFU)

typedef struct HsTp_TxContextType_tag {
    uint8     data[HSTP_MAX_SDU];
    uint16    length;
    uint16    offset;
    uint8     sequenceNumber;
    uint8     retries;
    boolean   active;
    PduIdType pduId;
} HsTp_TxContextType;

typedef struct HsTp_RxContextType_tag {
    uint8   data[HSTP_MAX_SDU];
    uint16  length;
    uint16  received;
    uint8   expectedSequence;
    boolean active;
    boolean complete;
} HsTp_RxContextType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static HsTp_TxContextType HsTp_TxContexts[HSTP_NUM_CHANNELS];
static HsTp_RxContextType HsTp_RxContexts[HSTP_NUM_CHANNELS];
static boolean HsTp_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define HSTP_WEAK   __attribute__((weak))
#else
#define HSTP_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

HSTP_WEAK Std_ReturnType HsTp_Hal_Transmit(uint8 channel, PduIdType pduId,
                                           const uint8 *data, uint16 length)
{
    (void)channel;
    (void)pduId;
    (void)data;
    (void)length;
    return E_OK;
}

/**
 * @brief  构造并发送单帧。
 */
static Std_ReturnType HsTp_SendSingleFrame(uint8 channel, PduIdType pduId,
                                           const uint8 *sdu, uint16 length)
{
    uint8 frame[HSTP_FRAME_SIZE];
    uint16 i;

    frame[0] = HSTP_PCI_SF;
    frame[1] = (uint8)((length >> 8U) & 0xFFU);
    frame[2] = (uint8)(length & 0xFFU);
    for (i = 0U; i < length; ++i) {
        frame[i + 3U] = sdu[i];
    }

    return HsTp_Hal_Transmit(channel, pduId, frame,
                             (uint16)(length + 3U));
}

/**
 * @brief  发送一帧连续帧，成功后才推进发送偏移。
 */
static Std_ReturnType HsTp_SendNextCf(uint8 channel, PduIdType pduId)
{
    HsTp_TxContextType *tx = &HsTp_TxContexts[channel];
    uint8 frame[HSTP_FRAME_SIZE];
    Std_ReturnType result;
    uint16 remaining;
    uint16 i;

    remaining = (uint16)(tx->length - tx->offset);
    if (remaining == 0U) {
        tx->active = FALSE;
        return E_OK;
    }

    frame[0] = (uint8)(HSTP_PCI_CF | (tx->sequenceNumber & 0x0FU));
    for (i = 0U; i < HSTP_CF_MAX_DATA; ++i) {
        frame[i + 1U] = (i < remaining) ? tx->data[tx->offset + i]
                                        : HSTP_PAD_BYTE;
    }

    result = HsTp_Hal_Transmit(channel, pduId, frame, HSTP_FRAME_SIZE);
    if (result == E_OK) {
        tx->sequenceNumber = (uint8)((tx->sequenceNumber + 1U) & 0x0FU);
        tx->offset = (uint16)(tx->offset +
                              ((remaining > HSTP_CF_MAX_DATA)
                                   ? HSTP_CF_MAX_DATA
                                   : remaining));
    }
    return result;
}

void HsTp_Init(void)
{
    uint8 ch;

    for (ch = 0U; ch < HSTP_NUM_CHANNELS; ++ch) {
        HsTp_TxContexts[ch].length = 0U;
        HsTp_TxContexts[ch].offset = 0U;
        HsTp_TxContexts[ch].sequenceNumber = 1U;
        HsTp_TxContexts[ch].retries = 0U;
        HsTp_TxContexts[ch].active = FALSE;
        HsTp_TxContexts[ch].pduId = 0U;

        HsTp_RxContexts[ch].length = 0U;
        HsTp_RxContexts[ch].received = 0U;
        HsTp_RxContexts[ch].expectedSequence = 1U;
        HsTp_RxContexts[ch].active = FALSE;
        HsTp_RxContexts[ch].complete = FALSE;
    }
    HsTp_Initialized = TRUE;
}

void HsTp_MainFunction(void)
{
    uint8 ch;

    if (HsTp_Initialized == FALSE) {
        return;
    }

    for (ch = 0U; ch < HSTP_NUM_CHANNELS; ++ch) {
        HsTp_TxContextType *tx = &HsTp_TxContexts[ch];

        if (tx->active == FALSE) {
            continue;
        }

        if (HsTp_SendNextCf(ch, tx->pduId) == E_OK) {
            tx->retries = 0U;
        } else {
            ++tx->retries;
            if (tx->retries >= HSTP_RETRY_LIMIT) {
                tx->active = FALSE;
                BSW_DET_REPORT(BSW_MODULE_ID_HSTP, BSW_API_MAIN_FUNCTION,
                               BSW_E_INTERNAL);
            }
        }
    }
}

Std_ReturnType HsTp_Transmit(PduIdType TxPduId,
                             const PduInfoType *PduInfoPtr)
{
    HsTp_TxContextType *tx;
    Std_ReturnType result;
    uint8 frame[HSTP_FRAME_SIZE];
    uint16 length;
    uint16 i;
    uint8 ch;

    if ((HsTp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_HSTP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    length = PduInfoPtr->SduLength;
    if ((length == 0U) || (length > HSTP_MAX_SDU)) {
        BSW_DET_REPORT(BSW_MODULE_ID_HSTP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    ch = (uint8)(TxPduId % HSTP_NUM_CHANNELS);
    tx = &HsTp_TxContexts[ch];
    if (tx->active == TRUE) {
        return E_NOT_OK;
    }

    if (length <= HSTP_SF_MAX_DATA) {
        return HsTp_SendSingleFrame(ch, TxPduId, PduInfoPtr->SduDataPtr,
                                    length);
    }

    for (i = 0U; i < length; ++i) {
        tx->data[i] = PduInfoPtr->SduDataPtr[i];
    }
    tx->length = length;
    tx->offset = HSTP_SF_MAX_DATA;
    tx->sequenceNumber = 1U;
    tx->retries = 0U;
    tx->pduId = TxPduId;

    frame[0] = HSTP_PCI_FF;
    frame[1] = (uint8)((length >> 8U) & 0xFFU);
    frame[2] = (uint8)(length & 0xFFU);
    for (i = 0U; i < HSTP_SF_MAX_DATA; ++i) {
        frame[i + 3U] = tx->data[i];
    }

    result = HsTp_Hal_Transmit(ch, TxPduId, frame, HSTP_FRAME_SIZE);
    if (result == E_OK) {
        tx->active = TRUE;
    }
    return result;
}

void HsTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % HSTP_NUM_CHANNELS);
    HsTp_RxContextType *rx = &HsTp_RxContexts[channel];
    const uint8 *data;
    uint8 pci;
    uint16 total;
    uint16 i;

    if ((HsTp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < 3U)) {
        return;
    }

    data = PduInfoPtr->SduDataPtr;
    pci = (uint8)(data[0] & 0xF0U);

    switch (pci) {
    case HSTP_PCI_SF:
        total = (uint16)(((uint16)data[1] << 8U) | (uint16)data[2]);
        if ((total == 0U) || (total > HSTP_SF_MAX_DATA) ||
            (total > (uint16)(PduInfoPtr->SduLength - 3U))) {
            BSW_DET_REPORT(BSW_MODULE_ID_HSTP, BSW_API_RX_INDICATION,
                           BSW_E_PARAM_LENGTH);
            return;
        }
        for (i = 0U; i < total; ++i) {
            rx->data[i] = data[i + 3U];
        }
        rx->length = total;
        rx->received = total;
        rx->active = FALSE;
        rx->complete = TRUE;
        break;

    case HSTP_PCI_FF:
        total = (uint16)(((uint16)data[1] << 8U) | (uint16)data[2]);
        if ((total <= HSTP_SF_MAX_DATA) || (total > HSTP_MAX_SDU)) {
            BSW_DET_REPORT(BSW_MODULE_ID_HSTP, BSW_API_RX_INDICATION,
                           BSW_E_PARAM_LENGTH);
            return;
        }
        rx->length = total;
        rx->received = 0U;
        rx->expectedSequence = 1U;
        rx->complete = FALSE;
        for (i = 3U; (i < PduInfoPtr->SduLength) && (rx->received < rx->length);
             ++i) {
            rx->data[rx->received] = data[i];
            ++rx->received;
        }
        rx->active = TRUE;
        break;

    case HSTP_PCI_CF:
        if (rx->active == FALSE) {
            return;
        }
        if ((uint8)(data[0] & 0x0FU) != rx->expectedSequence) {
            BSW_DET_REPORT(BSW_MODULE_ID_HSTP, BSW_API_RX_INDICATION,
                           BSW_E_INTERNAL);
            rx->active = FALSE;
            return;
        }
        rx->expectedSequence =
            (uint8)((rx->expectedSequence + 1U) & 0x0FU);
        for (i = 1U; (i < PduInfoPtr->SduLength) && (rx->received < rx->length);
             ++i) {
            rx->data[rx->received] = data[i];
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

void HsTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    uint8 channel;

    if (HsTp_Initialized == FALSE) {
        return;
    }

    channel = (uint8)(TxPduId % HSTP_NUM_CHANNELS);
    if (result != E_OK) {
        HsTp_TxContexts[channel].active = FALSE;
        BSW_DET_REPORT(BSW_MODULE_ID_HSTP, BSW_API_TX_CONFIRMATION,
                       BSW_E_INTERNAL);
    }
}

Std_ReturnType HsTp_GetRxData(uint8 channel, uint8 *data, uint16 *length)
{
    HsTp_RxContextType *rx;
    uint16 i;

    if ((channel >= HSTP_NUM_CHANNELS) || (data == NULL_PTR) ||
        (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_HSTP, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    rx = &HsTp_RxContexts[channel];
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

void HsTp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_HSTP, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_HSTP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
