/**
 * @file    CanTp.c
 * @brief   CanTp 实现：ISO 15765-2 单帧/首帧/连续帧/流控与序列号/超时校验。
 */

#include "CanTp.h"
#include "CanIf.h"
#include "PduR.h"
#include "Det.h"

#define CANTP_PCI_SF                ((uint8)0x0U)
#define CANTP_PCI_FF                ((uint8)0x1U)
#define CANTP_PCI_CF                ((uint8)0x2U)
#define CANTP_PCI_FC                ((uint8)0x3U)
#define CANTP_NBS_TIMEOUT_CYCLES    ((uint16)100U)
#define CANTP_NCR_TIMEOUT_CYCLES    ((uint16)100U)
#define CANTP_FS_CTS                ((uint8)0U)
#define CANTP_FS_WAIT               ((uint8)1U)
#define CANTP_FS_OVFLW              ((uint8)2U)

typedef struct CanTp_TxChannelType_tag {
    uint8     data[CANTP_MAX_SDU];
    uint16    length;
    uint16    offset;
    uint8     sequenceNumber;
    boolean   active;
    PduIdType pduId;
    boolean   waitFc;
    uint8     blockSize;
    uint8     blockRemaining;
    uint16    stMinCycles;
    uint16    stMinCounter;
    uint16    waitTimer;
} CanTp_TxChannelType;

typedef struct CanTp_RxChannelType_tag {
    uint8     data[CANTP_MAX_SDU];
    uint16    length;
    uint16    received;
    uint8     sequenceNumber;
    boolean   active;
    PduIdType pduId;
    uint16    timeout;
} CanTp_RxChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static CanTp_TxChannelType CanTp_TxChannels[BSW_CFG_CANTP_MAX_CHANNEL];
static CanTp_RxChannelType CanTp_RxChannels[BSW_CFG_CANTP_MAX_CHANNEL];
static boolean CanTp_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static uint8 CanTp_ChannelOf(PduIdType pduId)
{
    return (uint8)(pduId % BSW_CFG_CANTP_MAX_CHANNEL);
}

static Std_ReturnType CanTp_SendFrame(PduIdType pduId, const uint8 *data,
                                      uint8 length)
{
    PduInfoType info;

    info.SduDataPtr = (uint8 *)data;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = length;
    return CanIf_Transmit(pduId, &info);
}

static void CanTp_SendFlowControl(PduIdType rxPduId, uint8 flowStatus,
                                  uint8 blockSize, uint8 stMin)
{
    uint8 frame[3];

    frame[0] = (uint8)((uint8)(CANTP_PCI_FC << 4U) |
                       (uint8)(flowStatus & 0x0FU));
    frame[1] = blockSize;
    frame[2] = stMin;
    if (CanIf_IsInitialized() == TRUE) {
        (void)CanTp_SendFrame((PduIdType)CanTp_ChannelOf(rxPduId), frame, 3U);
    }
}

/**
 * @brief  把 STmin 编码转换为主函数周期数。
 */
static uint16 CanTp_StMinToCycles(uint8 stMin)
{
    uint16 period = (uint16)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;
    uint16 cycles;

    if (period == 0U) {
        period = 1U;
    }
    if (stMin <= 0x7FU) {
        cycles = (uint16)((stMin + period - 1U) / period);
        return (cycles == 0U) ? 0U : cycles;
    }
    if ((stMin >= 0xF1U) && (stMin <= 0xF9U)) {
        return 1U;
    }
    return 1U;
}

void CanTp_Init(void)
{
    uint8 ch;

    for (ch = 0U; ch < BSW_CFG_CANTP_MAX_CHANNEL; ++ch) {
        CanTp_TxChannels[ch].active = FALSE;
        CanTp_TxChannels[ch].length = 0U;
        CanTp_TxChannels[ch].offset = 0U;
        CanTp_TxChannels[ch].sequenceNumber = 0U;
        CanTp_TxChannels[ch].waitFc = FALSE;
        CanTp_TxChannels[ch].blockSize = 0U;
        CanTp_TxChannels[ch].blockRemaining = 0U;
        CanTp_TxChannels[ch].stMinCycles = 0U;
        CanTp_TxChannels[ch].stMinCounter = 0U;
        CanTp_TxChannels[ch].waitTimer = 0U;
        CanTp_RxChannels[ch].active = FALSE;
        CanTp_RxChannels[ch].received = 0U;
        CanTp_RxChannels[ch].length = 0U;
        CanTp_RxChannels[ch].sequenceNumber = 1U;
        CanTp_RxChannels[ch].timeout = 0U;
    }
    CanTp_Initialized = TRUE;
}

void CanTp_DeInit(void)
{
    CanTp_Initialized = FALSE;
}

Std_ReturnType CanTp_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 ch = CanTp_ChannelOf(TxPduId);
    CanTp_TxChannelType *tx;
    uint8 frame[8];
    uint16 i;
    Std_ReturnType ret;

    if ((CanTp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANTP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((PduInfoPtr->SduLength == 0U) ||
        (PduInfoPtr->SduLength > CANTP_MAX_SDU)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANTP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    tx = &CanTp_TxChannels[ch];

    if (PduInfoPtr->SduLength <= 7U) {
        frame[0] = (uint8)PduInfoPtr->SduLength;
        for (i = 0U; i < PduInfoPtr->SduLength; ++i) {
            frame[i + 1U] = PduInfoPtr->SduDataPtr[i];
        }
        return CanTp_SendFrame(TxPduId, frame,
                               (uint8)(PduInfoPtr->SduLength + 1U));
    }

    if (tx->active == TRUE) {
        return E_NOT_OK;
    }

    tx->length = PduInfoPtr->SduLength;
    tx->offset = 0U;
    tx->sequenceNumber = 1U;
    tx->pduId = TxPduId;
    for (i = 0U; i < tx->length; ++i) {
        tx->data[i] = PduInfoPtr->SduDataPtr[i];
    }

    frame[0] = (uint8)(0x10U | ((tx->length >> 8U) & 0x0FU));
    frame[1] = (uint8)(tx->length & 0xFFU);
    for (i = 0U; i < 6U; ++i) {
        frame[i + 2U] = tx->data[i];
    }
    tx->offset = 6U;
    tx->active = TRUE;
    tx->waitFc = TRUE;
    tx->blockSize = 0U;
    tx->blockRemaining = 0U;
    tx->stMinCycles = 0U;
    tx->stMinCounter = 0U;
    tx->waitTimer = 0U;

    ret = CanTp_SendFrame(TxPduId, frame, 8U);
    if (ret != E_OK) {
        tx->active = FALSE;
        tx->waitFc = FALSE;
    }
    return ret;
}

void CanTp_MainFunction(void)
{
    uint8 ch;

    if (CanTp_Initialized == FALSE) {
        return;
    }

    for (ch = 0U; ch < BSW_CFG_CANTP_MAX_CHANNEL; ++ch) {
        CanTp_TxChannelType *tx = &CanTp_TxChannels[ch];
        CanTp_RxChannelType *rx = &CanTp_RxChannels[ch];
        uint8 frame[8];
        uint16 remaining;
        uint16 chunk;
        uint16 i;

        if ((rx->active == TRUE) &&
            (rx->timeout < CANTP_NCR_TIMEOUT_CYCLES)) {
            ++rx->timeout;
            if (rx->timeout >= CANTP_NCR_TIMEOUT_CYCLES) {
                rx->active = FALSE;
                PduR_CanTpRxIndication(rx->pduId, NTFRSLT_E_TIMEOUT_Cr);
            }
        }

        if (tx->active == FALSE) {
            continue;
        }
        if (tx->waitFc == TRUE) {
            ++tx->waitTimer;
            if (tx->waitTimer >= CANTP_NBS_TIMEOUT_CYCLES) {
                tx->active = FALSE;
                tx->waitFc = FALSE;
                PduR_CanTpTxConfirmation(tx->pduId, NTFRSLT_E_TIMEOUT_Bs);
            }
            continue;
        }
        if ((tx->blockSize != 0U) && (tx->blockRemaining == 0U)) {
            tx->waitFc = TRUE;
            tx->waitTimer = 0U;
            continue;
        }
        if (tx->stMinCounter > 0U) {
            --tx->stMinCounter;
            continue;
        }
        remaining = (uint16)(tx->length - tx->offset);
        if (remaining == 0U) {
            tx->active = FALSE;
            PduR_CanTpTxConfirmation(tx->pduId, NTFRSLT_OK);
            continue;
        }

        chunk = (remaining > 7U) ? 7U : remaining;
        frame[0] = (uint8)(0x20U | (tx->sequenceNumber & 0x0FU));
        tx->sequenceNumber = (uint8)((tx->sequenceNumber + 1U) & 0x0FU);
        for (i = 0U; i < 7U; ++i) {
            frame[i + 1U] = (i < chunk) ? tx->data[tx->offset + i] : 0xAAU;
        }
        if (CanTp_SendFrame(tx->pduId, frame, 8U) == E_OK) {
            tx->offset = (uint16)(tx->offset + chunk);
            if (tx->blockSize != 0U) {
                --tx->blockRemaining;
            }
            tx->stMinCounter = tx->stMinCycles;
        }
    }
}

void CanTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 ch = CanTp_ChannelOf(RxPduId);
    CanTp_RxChannelType *rx = &CanTp_RxChannels[ch];
    uint8 pci;
    PduInfoType outInfo;
    PduLengthType bufferSize;
    uint16 i;
    uint16 chunk;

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
        if ((outInfo.SduLength == 0U) ||
            (outInfo.SduLength > (uint16)(PduInfoPtr->SduLength - 1U))) {
            return;
        }
        bufferSize = CANTP_MAX_SDU;
        if (PduR_CanTpStartOfReception(RxPduId, &outInfo,
                                       outInfo.SduLength,
                                       &bufferSize) == BUFREQ_OK) {
            (void)PduR_CanTpCopyRxData(RxPduId, &outInfo, &bufferSize);
            PduR_CanTpRxIndication(RxPduId, NTFRSLT_OK);
        }
        break;

    case CANTP_PCI_FF:
        if (PduInfoPtr->SduLength < 2U) {
            return;
        }
        rx->length = (uint16)(((uint16)(PduInfoPtr->SduDataPtr[0] & 0x0FU)
                               << 8U) |
                              (uint16)PduInfoPtr->SduDataPtr[1]);
        rx->received = 0U;
        rx->sequenceNumber = 1U;
        rx->pduId = RxPduId;
        rx->timeout = 0U;
        if ((rx->length <= 7U) || (rx->length > CANTP_MAX_SDU)) {
            return;
        }
        bufferSize = CANTP_MAX_SDU;
        if (PduR_CanTpStartOfReception(RxPduId, PduInfoPtr, rx->length,
                                       &bufferSize) != BUFREQ_OK) {
            CanTp_SendFlowControl(RxPduId, CANTP_FS_OVFLW, 0U, 0U);
            return;
        }
        chunk = (uint16)(PduInfoPtr->SduLength - 2U);
        if (chunk > 6U) {
            chunk = 6U;
        }
        if (chunk > rx->length) {
            chunk = rx->length;
        }
        outInfo.SduDataPtr = &PduInfoPtr->SduDataPtr[2];
        outInfo.SduMetaDataPtr = NULL_PTR;
        outInfo.SduLength = chunk;
        (void)PduR_CanTpCopyRxData(RxPduId, &outInfo, &bufferSize);
        for (i = 0U; i < chunk; ++i) {
            rx->data[rx->received] = PduInfoPtr->SduDataPtr[2U + i];
            ++rx->received;
        }
        rx->active = TRUE;
        CanTp_SendFlowControl(RxPduId, CANTP_FS_CTS, 8U, 0U);
        break;

    case CANTP_PCI_CF:
        if ((rx->active == FALSE) || (PduInfoPtr->SduLength < 2U)) {
            return;
        }
        if ((uint8)(PduInfoPtr->SduDataPtr[0] & 0x0FU) !=
            rx->sequenceNumber) {
            rx->active = FALSE;
            PduR_CanTpRxIndication(rx->pduId, NTFRSLT_E_WRONG_SN);
            return;
        }
        chunk = (uint16)(PduInfoPtr->SduLength - 1U);
        if (chunk > (uint16)(rx->length - rx->received)) {
            chunk = (uint16)(rx->length - rx->received);
        }
        outInfo.SduDataPtr = &PduInfoPtr->SduDataPtr[1];
        outInfo.SduMetaDataPtr = NULL_PTR;
        outInfo.SduLength = chunk;
        bufferSize = (PduLengthType)(CANTP_MAX_SDU - rx->received);
        (void)PduR_CanTpCopyRxData(rx->pduId, &outInfo, &bufferSize);
        for (i = 0U; i < chunk; ++i) {
            rx->data[rx->received] = PduInfoPtr->SduDataPtr[1U + i];
            ++rx->received;
        }
        rx->timeout = 0U;
        if (rx->received >= rx->length) {
            rx->active = FALSE;
            PduR_CanTpRxIndication(rx->pduId, NTFRSLT_OK);
        } else {
            rx->sequenceNumber = (uint8)((rx->sequenceNumber + 1U) & 0x0FU);
        }
        break;

    case CANTP_PCI_FC:
    {
        CanTp_TxChannelType *tx = &CanTp_TxChannels[ch];
        uint8 fs;
        uint8 stMin;

        if ((tx->active == FALSE) || (tx->waitFc == FALSE) ||
            (PduInfoPtr->SduLength < 3U)) {
            return;
        }
        fs = (uint8)(PduInfoPtr->SduDataPtr[1] & 0x0FU);
        stMin = (PduInfoPtr->SduLength >= 4U) ? PduInfoPtr->SduDataPtr[3]
                                              : 0U;
        if (fs == CANTP_FS_CTS) {
            tx->waitFc = FALSE;
            tx->waitTimer = 0U;
            tx->blockSize = PduInfoPtr->SduDataPtr[2];
            tx->blockRemaining = tx->blockSize;
            tx->stMinCycles = CanTp_StMinToCycles(stMin);
            tx->stMinCounter = 0U;
        } else if (fs == CANTP_FS_WAIT) {
            tx->waitTimer = 0U;
        } else if (fs == CANTP_FS_OVFLW) {
            tx->active = FALSE;
            tx->waitFc = FALSE;
            PduR_CanTpTxConfirmation(tx->pduId, NTFRSLT_E_NO_BUFFER);
        } else {
            /* 保留未知流控状态。 */
        }
        break;
    }

    default:
        break;
    }
}

void CanTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    uint8 ch;

    if ((result == E_OK) || (CanTp_Initialized == FALSE)) {
        return;
    }
    ch = CanTp_ChannelOf(TxPduId);
    if (CanTp_TxChannels[ch].active == TRUE) {
        CanTp_TxChannels[ch].active = FALSE;
        CanTp_TxChannels[ch].waitFc = FALSE;
        PduR_CanTpTxConfirmation(TxPduId, NTFRSLT_E_ABORT);
    }
}

void CanTp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANTP, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CANTP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
