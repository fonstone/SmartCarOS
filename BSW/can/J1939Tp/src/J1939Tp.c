/**
 * @file    J1939Tp.c
 * @brief   J1939Tp 实现：BAM/CMDT 分段发送 + TP.CM/TP.DT 重组。
 */

#include "J1939Tp.h"
#include "CanIf.h"
#include "Det.h"

#define J1939TP_TX_IDLE         ((uint8)0U)
#define J1939TP_TX_WAIT_CTS     ((uint8)1U)
#define J1939TP_TX_SEND_DT      ((uint8)2U)
#define J1939TP_TX_WAIT_EOM     ((uint8)3U)

#define J1939TP_PAD_BYTE        ((uint8)0xFFU)

typedef struct J1939Tp_TxContextType_tag {
    uint8     data[J1939TP_MAX_SDU];
    uint16    length;
    uint16    offset;
    uint8     state;
    uint8     totalPackets;
    uint8     sequenceNumber;
    uint8     destination;
    uint32    pgn;
    uint16    timer;
    boolean   broadcast;
} J1939Tp_TxContextType;

typedef struct J1939Tp_RxContextType_tag {
    uint8   data[J1939TP_MAX_SDU];
    uint16  length;
    uint16  received;
    uint8   expectedSequence;
    uint8   totalPackets;
    uint32  pgn;
    boolean active;
    boolean complete;
    boolean broadcast;
} J1939Tp_RxContextType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static J1939Tp_TxContextType J1939Tp_TxContexts[J1939TP_NUM_CHANNELS];
static J1939Tp_RxContextType J1939Tp_RxContexts[J1939TP_NUM_CHANNELS];
static boolean J1939Tp_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  通过 CanIf 发送一个 8 字节 TP 帧。
 */
static Std_ReturnType J1939Tp_SendFrame(PduIdType pduId,
                                        const uint8 *frame)
{
    PduInfoType info;

    info.SduDataPtr = (uint8 *)frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)J1939TP_CM_LENGTH;
    return CanIf_Transmit(pduId, &info);
}

/**
 * @brief  构造 TP.CM 帧。
 */
static void J1939Tp_BuildCm(uint8 *frame, uint8 control, uint16 size,
                            uint8 packets, uint32 pgn)
{
    frame[0] = control;
    frame[1] = (uint8)(size & 0xFFU);
    frame[2] = (uint8)((size >> 8U) & 0xFFU);
    frame[3] = packets;
    frame[4] = 0xFFU;
    frame[5] = (uint8)(pgn & 0xFFU);
    frame[6] = (uint8)((pgn >> 8U) & 0xFFU);
    frame[7] = (uint8)((pgn >> 16U) & 0xFFU);
}

/**
 * @brief  发送一帧 TP.DT，成功后才推进发送偏移与序号。
 */
static Std_ReturnType J1939Tp_SendNextDt(uint8 channel)
{
    J1939Tp_TxContextType *tx = &J1939Tp_TxContexts[channel];
    uint8 frame[J1939TP_CM_LENGTH];
    Std_ReturnType result;
    uint16 remaining;
    uint16 i;
    PduIdType dtPdu = (PduIdType)(J1939TP_DT_PDU_BASE +
                                  (PduIdType)channel);

    remaining = (uint16)(tx->length - tx->offset);

    frame[0] = tx->sequenceNumber;
    for (i = 0U; i < (uint16)J1939TP_DT_PAYLOAD; ++i) {
        frame[i + 1U] = (i < remaining) ? tx->data[tx->offset + i]
                                        : J1939TP_PAD_BYTE;
    }

    result = J1939Tp_SendFrame(dtPdu, frame);
    if (result == E_OK) {
        tx->sequenceNumber = (tx->sequenceNumber == 0xFFU)
                                 ? (uint8)1U
                                 : (uint8)(tx->sequenceNumber + 1U);
        tx->offset = (uint16)(tx->offset +
                              ((remaining > (uint16)J1939TP_DT_PAYLOAD)
                                   ? (uint16)J1939TP_DT_PAYLOAD
                                   : remaining));
        tx->timer = (tx->broadcast == TRUE) ? J1939TP_BAM_GAP_CYCLES : 0U;
    }
    return result;
}

/**
 * @brief  发送 CTS，允许对端一次发送全部包。
 */
static void J1939Tp_SendCts(uint8 channel, const J1939Tp_RxContextType *rx)
{
    uint8 frame[J1939TP_CM_LENGTH];
    PduIdType cmPdu = (PduIdType)(J1939TP_CM_PDU_BASE +
                                  (PduIdType)channel);

    J1939Tp_BuildCm(frame, J1939TP_CM_CTS, rx->length, rx->totalPackets,
                    rx->pgn);
    frame[4] = 0x01U;    /* 从第 1 包开始。 */
    (void)J1939Tp_SendFrame(cmPdu, frame);
}

/**
 * @brief  发送 ABORT 终止对端发送。
 */
static void J1939Tp_SendAbort(uint8 channel, uint32 pgn)
{
    uint8 frame[J1939TP_CM_LENGTH];
    PduIdType cmPdu = (PduIdType)(J1939TP_CM_PDU_BASE +
                                  (PduIdType)channel);

    J1939Tp_BuildCm(frame, J1939TP_CM_ABORT, 0U, 0U, pgn);
    (void)J1939Tp_SendFrame(cmPdu, frame);
}

/**
 * @brief  发送 EOM_ACK，确认点对点接收完成。
 */
static void J1939Tp_SendEomAck(uint8 channel,
                               const J1939Tp_RxContextType *rx)
{
    uint8 frame[J1939TP_CM_LENGTH];
    PduIdType cmPdu = (PduIdType)(J1939TP_CM_PDU_BASE +
                                  (PduIdType)channel);

    J1939Tp_BuildCm(frame, J1939TP_CM_EOM_ACK, rx->length,
                    rx->totalPackets, rx->pgn);
    (void)J1939Tp_SendFrame(cmPdu, frame);
}

/**
 * @brief  追加一帧 TP.DT 数据，必要时置完成标志。
 */
static void J1939Tp_RxData(uint8 channel, const uint8 *data,
                           PduLengthType length)
{
    J1939Tp_RxContextType *rx = &J1939Tp_RxContexts[channel];
    uint16 i;

    for (i = 1U; (i < (uint16)length) && (rx->received < rx->length); ++i) {
        rx->data[rx->received] = data[i];
        ++rx->received;
    }

    rx->expectedSequence = (rx->expectedSequence == 0xFFU)
                               ? (uint8)1U
                               : (uint8)(rx->expectedSequence + 1U);

    if (rx->received >= rx->length) {
        rx->active = FALSE;
        rx->complete = TRUE;
        if (rx->broadcast == FALSE) {
            J1939Tp_SendEomAck(channel, rx);
        }
    }
}

void J1939Tp_Init(void)
{
    uint8 ch;

    for (ch = 0U; ch < J1939TP_NUM_CHANNELS; ++ch) {
        J1939Tp_TxContexts[ch].length = 0U;
        J1939Tp_TxContexts[ch].offset = 0U;
        J1939Tp_TxContexts[ch].state = J1939TP_TX_IDLE;
        J1939Tp_TxContexts[ch].totalPackets = 0U;
        J1939Tp_TxContexts[ch].sequenceNumber = 1U;
        J1939Tp_TxContexts[ch].destination = J1939TP_BROADCAST_ADDRESS;
        J1939Tp_TxContexts[ch].pgn = J1939TP_DEFAULT_PGN;
        J1939Tp_TxContexts[ch].timer = 0U;
        J1939Tp_TxContexts[ch].broadcast = TRUE;

        J1939Tp_RxContexts[ch].length = 0U;
        J1939Tp_RxContexts[ch].received = 0U;
        J1939Tp_RxContexts[ch].expectedSequence = 1U;
        J1939Tp_RxContexts[ch].totalPackets = 0U;
        J1939Tp_RxContexts[ch].pgn = J1939TP_DEFAULT_PGN;
        J1939Tp_RxContexts[ch].active = FALSE;
        J1939Tp_RxContexts[ch].complete = FALSE;
        J1939Tp_RxContexts[ch].broadcast = TRUE;
    }
    J1939Tp_Initialized = TRUE;
}

void J1939Tp_MainFunction(void)
{
    uint8 ch;

    if (J1939Tp_Initialized == FALSE) {
        return;
    }

    for (ch = 0U; ch < J1939TP_NUM_CHANNELS; ++ch) {
        J1939Tp_TxContextType *tx = &J1939Tp_TxContexts[ch];

        switch (tx->state) {
        case J1939TP_TX_SEND_DT:
            if (tx->timer > 0U) {
                --tx->timer;
                break;
            }
            if (tx->offset >= tx->length) {
                if (tx->broadcast == TRUE) {
                    tx->state = J1939TP_TX_IDLE;
                } else {
                    tx->state = J1939TP_TX_WAIT_EOM;
                    tx->timer = 0U;
                }
            } else {
                (void)J1939Tp_SendNextDt(ch);
            }
            break;

        case J1939TP_TX_WAIT_CTS:
            if (++tx->timer > J1939TP_CTS_TIMEOUT) {
                tx->state = J1939TP_TX_IDLE;
                BSW_DET_REPORT(BSW_MODULE_ID_J1939TP,
                               BSW_API_MAIN_FUNCTION, BSW_E_INTERNAL);
            }
            break;

        case J1939TP_TX_WAIT_EOM:
            if (++tx->timer > J1939TP_EOM_TIMEOUT) {
                tx->state = J1939TP_TX_IDLE;
                BSW_DET_REPORT(BSW_MODULE_ID_J1939TP,
                               BSW_API_MAIN_FUNCTION, BSW_E_INTERNAL);
            }
            break;

        case J1939TP_TX_IDLE:
        default:
            break;
        }
    }
}

Std_ReturnType J1939Tp_Transmit(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr)
{
    J1939Tp_TxContextType *tx;
    uint8 frame[J1939TP_CM_LENGTH];
    Std_ReturnType result;
    uint16 length;
    uint16 i;
    uint8 ch;
    PduIdType cmPdu;

    if ((J1939Tp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939TP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    length = PduInfoPtr->SduLength;
    if ((length == 0U) || (length > J1939TP_MAX_SDU)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939TP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    ch = (uint8)(TxPduId % J1939TP_NUM_CHANNELS);
    tx = &J1939Tp_TxContexts[ch];
    if (tx->state != J1939TP_TX_IDLE) {
        return E_NOT_OK;
    }

    for (i = 0U; i < length; ++i) {
        tx->data[i] = PduInfoPtr->SduDataPtr[i];
    }
    tx->length = length;
    tx->offset = 0U;
    tx->totalPackets = (uint8)((length + (uint16)J1939TP_DT_PAYLOAD - 1U) /
                               (uint16)J1939TP_DT_PAYLOAD);
    tx->sequenceNumber = 1U;
    tx->pgn = J1939TP_DEFAULT_PGN;
    tx->destination = J1939TP_BROADCAST_ADDRESS;
    if (PduInfoPtr->SduMetaDataPtr != NULL_PTR) {
        tx->destination = PduInfoPtr->SduMetaDataPtr[0];
    }
    tx->broadcast = (tx->destination == J1939TP_BROADCAST_ADDRESS) ? TRUE
                                                                  : FALSE;
    tx->timer = 0U;

    cmPdu = (PduIdType)(J1939TP_CM_PDU_BASE + (PduIdType)ch);
    J1939Tp_BuildCm(frame,
                    (tx->broadcast == TRUE) ? J1939TP_CM_BAM
                                            : J1939TP_CM_RTS,
                    length, tx->totalPackets, tx->pgn);

    result = J1939Tp_SendFrame(cmPdu, frame);
    if (result == E_OK) {
        tx->state = (tx->broadcast == TRUE) ? J1939TP_TX_SEND_DT
                                            : J1939TP_TX_WAIT_CTS;
    }
    return result;
}

void J1939Tp_RxIndication(PduIdType RxPduId,
                          const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % J1939TP_NUM_CHANNELS);
    J1939Tp_TxContextType *tx = &J1939Tp_TxContexts[channel];
    J1939Tp_RxContextType *rx = &J1939Tp_RxContexts[channel];
    const uint8 *data;
    uint16 size;
    uint32 pgn;

    if ((J1939Tp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength == 0U)) {
        return;
    }

    data = PduInfoPtr->SduDataPtr;

    /* 接收中的数据帧优先按序号识别（TP.CM 控制字可能与之重叠）。 */
    if ((rx->active == TRUE) && (data[0] == rx->expectedSequence)) {
        J1939Tp_RxData(channel, data, PduInfoPtr->SduLength);
        return;
    }

    if (PduInfoPtr->SduLength < (PduLengthType)J1939TP_CM_LENGTH) {
        return;
    }

    size = (uint16)((uint16)data[1] | ((uint16)data[2] << 8U));
    pgn = ((uint32)data[5] | ((uint32)data[6] << 8U) |
           ((uint32)data[7] << 16U));

    switch (data[0]) {
    case J1939TP_CM_BAM:
        if (size > J1939TP_MAX_SDU) {
            BSW_DET_REPORT(BSW_MODULE_ID_J1939TP, BSW_API_RX_INDICATION,
                           BSW_E_PARAM_LENGTH);
            return;
        }
        rx->length = size;
        rx->received = 0U;
        rx->expectedSequence = 1U;
        rx->totalPackets = data[3];
        rx->pgn = pgn;
        rx->active = TRUE;
        rx->complete = FALSE;
        rx->broadcast = TRUE;
        break;

    case J1939TP_CM_RTS:
        if (size > J1939TP_MAX_SDU) {
            BSW_DET_REPORT(BSW_MODULE_ID_J1939TP, BSW_API_RX_INDICATION,
                           BSW_E_PARAM_LENGTH);
            J1939Tp_SendAbort(channel, pgn);
            return;
        }
        rx->length = size;
        rx->received = 0U;
        rx->expectedSequence = 1U;
        rx->totalPackets = data[3];
        rx->pgn = pgn;
        rx->active = TRUE;
        rx->complete = FALSE;
        rx->broadcast = FALSE;
        J1939Tp_SendCts(channel, rx);
        break;

    case J1939TP_CM_CTS:
        if (tx->state == J1939TP_TX_WAIT_CTS) {
            tx->state = J1939TP_TX_SEND_DT;
            tx->timer = 0U;
        }
        break;

    case J1939TP_CM_EOM_ACK:
        if (tx->state == J1939TP_TX_WAIT_EOM) {
            tx->state = J1939TP_TX_IDLE;
        }
        break;

    case J1939TP_CM_ABORT:
        tx->state = J1939TP_TX_IDLE;
        rx->active = FALSE;
        BSW_DET_REPORT(BSW_MODULE_ID_J1939TP, BSW_API_RX_INDICATION,
                       BSW_E_INTERNAL);
        break;

    default:
        break;
    }
}

void J1939Tp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    uint8 channel;

    if (J1939Tp_Initialized == FALSE) {
        return;
    }

    channel = (uint8)(TxPduId % J1939TP_NUM_CHANNELS);
    if (result != E_OK) {
        J1939Tp_TxContexts[channel].state = J1939TP_TX_IDLE;
        BSW_DET_REPORT(BSW_MODULE_ID_J1939TP, BSW_API_TX_CONFIRMATION,
                       BSW_E_INTERNAL);
    }
}

Std_ReturnType J1939Tp_GetRxData(uint8 channel, uint8 *data, uint16 *length)
{
    J1939Tp_RxContextType *rx;
    uint16 i;

    if ((channel >= J1939TP_NUM_CHANNELS) || (data == NULL_PTR) ||
        (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939TP, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    rx = &J1939Tp_RxContexts[channel];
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

void J1939Tp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939TP, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_J1939TP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
