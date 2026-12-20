/**
 * @file    DoIP.c
 * @brief   DoIP 实现：车辆发现/路由激活/诊断透传/活动检测/状态与电源模式/重试。
 */

#include "DoIP.h"
#include "SoAd.h"
#include "TcpIp.h"
#include "Bsw_Vin.h"
#include "Crypto.h"
#include "KeyM.h"
#include "Det.h"

#include <string.h>

extern void Dcm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

#define DOIP_CONNECTION_INVALID     ((uint8)0xFFU)
#define DOIP_NACK_INCORRECT_FORMAT  ((uint8)0x01U)
#define DOIP_RAW_QUEUE_FRAME_MAX    ((uint16)(DOIP_TLS_MAX_RECORD + 16U))
#define DOIP_TLS_RX_BUFFER_SIZE     ((uint16)(DOIP_TLS_MAX_RECORD * 2U))
#define DOIP_TLS_KEY_SLOT           ((uint32)7U)

typedef struct DoIP_ConnectionType_tag {
    DoIP_ConnectionStateType State;
    uint16                   TesterAddress;
    uint32                   InactivityTimer;
    boolean                  RoutingActivated;
    boolean                  TlsEnabled;
    uint8                    TlsState;
    uint8                    TlsClientRandom[16];
    uint8                    TlsServerRandom[16];
    uint8                    TlsSessionKey[16];
    uint32                   TlsTxSeq;
    uint32                   TlsRxSeq;
    uint8                    RxBuffer[DOIP_STREAM_BUFFER_SIZE];
    uint16                   RxLength;
    uint8                    TlsRxBuffer[DOIP_TLS_RX_BUFFER_SIZE];
    uint16                   TlsRxLength;
} DoIP_ConnectionType;

typedef struct DoIP_QueueEntryType_tag {
    uint8   Data[DOIP_RAW_QUEUE_FRAME_MAX];
    uint16  Length;
    boolean Used;
} DoIP_QueueEntryType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const uint8 DoIP_EntityId[6] = { 0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x02U };
static const uint8 DoIP_GroupId[6] = { 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U };

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static DoIP_ConnectionType DoIP_Connections[DOIP_NUM_CONNECTIONS];
static DoIP_QueueEntryType DoIP_Queue[DOIP_QUEUE_DEPTH];
static uint8 DoIP_QueuePdu[DOIP_QUEUE_DEPTH];
static boolean DoIP_QueueUdp[DOIP_QUEUE_DEPTH];
static uint8 DoIP_TxBuffer[DOIP_TLS_MAX_RECORD];
static uint8 DoIP_PayloadBuffer[DOIP_MAX_PAYLOAD];
static DoIP_StatisticsType DoIP_Statistics;
static uint32 DoIP_InactivityTimeout;
static boolean DoIP_TlsEnabled;
static boolean DoIP_TlsProfileValid;
static boolean DoIP_TlsCryptoReady;
static DoIP_TlsProfileType DoIP_TlsProfile;
static uint8 DoIP_TlsLastHandshake[DOIP_TLS_MAX_RECORD];
static uint16 DoIP_TlsLastHandshakeLength;
static uint8 DoIP_TlsLastTxRecord[DOIP_TLS_MAX_RECORD];
static uint16 DoIP_TlsLastTxRecordLength;
static PduIdType DoIP_LastRxPdu;
static uint8 DoIP_PowerMode;
static boolean DoIP_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static uint16 DoIP_ReadBe16(const uint8 *data)
{
    return (uint16)(((uint16)data[0] << 8U) | (uint16)data[1]);
}

static void DoIP_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8U);
    data[1] = (uint8)(value & 0xFFU);
}

static uint32 DoIP_ReadBe32(const uint8 *data)
{
    return ((uint32)data[0] << 24U) | ((uint32)data[1] << 16U) |
           ((uint32)data[2] << 8U) | (uint32)data[3];
}

static void DoIP_WriteBe32(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value >> 24U);
    data[1] = (uint8)((value >> 16U) & 0x000000FFUL);
    data[2] = (uint8)((value >> 8U) & 0x000000FFUL);
    data[3] = (uint8)(value & 0x000000FFUL);
}

static Std_ReturnType DoIP_TlsBuildAppRecord(uint8 connection,
                                             const uint8 *plain,
                                             uint16 plainLen,
                                             uint8 *record,
                                             uint16 capacity,
                                             uint16 *recordLen);
static Std_ReturnType DoIP_TlsFeedRecord(uint8 connection,
                                         const uint8 *record,
                                         uint16 recordLen);
static void DoIP_ProcessStream(uint8 connection, const uint8 *data,
                               uint16 len);

static Std_ReturnType DoIP_TransmitRawPdu(uint8 pduId, const uint8 *frame,
                                          uint16 length, boolean isUdp)
{
    PduInfoType info;
    TcpIp_SockAddrType dest;

    info.SduDataPtr = (uint8 *)frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = length;
    if (isUdp == TRUE) {
        dest.addr = TCPIP_BROADCAST_IP;
        dest.port = 13400U;
        return SoAd_TransmitTo((PduIdType)pduId, &info, &dest);
    }
    return SoAd_Transmit((PduIdType)pduId, &info);
}

static Std_ReturnType DoIP_EnqueueFrame(const uint8 *frame, uint16 length,
                                        uint8 pduId, boolean isUdp)
{
    uint8 i;
    uint16 j;

    if (length > DOIP_RAW_QUEUE_FRAME_MAX) {
        return E_NOT_OK;
    }
    for (i = 0U; i < DOIP_QUEUE_DEPTH; ++i) {
        if (DoIP_Queue[i].Used == FALSE) {
            for (j = 0U; j < length; ++j) {
                DoIP_Queue[i].Data[j] = frame[j];
            }
            DoIP_Queue[i].Length = length;
            DoIP_Queue[i].Used = TRUE;
            DoIP_QueuePdu[i] = pduId;
            DoIP_QueueUdp[i] = isUdp;
            return E_OK;
        }
    }
    return E_NOT_OK;
}

static Std_ReturnType DoIP_SendRawFrame(uint8 pduId, const uint8 *frame,
                                        uint16 length, boolean isUdp)
{
    Std_ReturnType ret;

    ret = DoIP_TransmitRawPdu(pduId, frame, length, isUdp);
    if (ret != E_OK) {
        ret = DoIP_EnqueueFrame(frame, length, pduId, isUdp);
    }
    if (ret == E_OK) {
        ++DoIP_Statistics.TxFrames;
    }
    return ret;
}

static uint16 DoIP_BuildDoipFrame(uint8 *frame, uint16 payloadType,
                                   const uint8 *payload,
                                   uint16 payloadLength)
{
    uint16 i;

    frame[0] = DOIP_PROTOCOL_VERSION;
    frame[1] = DOIP_INVERSE_PROTOCOL_VERSION;
    DoIP_WriteBe16(&frame[2], payloadType);
    DoIP_WriteBe32(&frame[4], (uint32)payloadLength);
    for (i = 0U; i < payloadLength; ++i) {
        frame[DOIP_HEADER_LENGTH + i] = payload[i];
    }
    return (uint16)(DOIP_HEADER_LENGTH + payloadLength);
}

static Std_ReturnType DoIP_SendFrameOnConn(uint8 connection, uint8 pduId,
                                           boolean isUdp,
                                           uint16 payloadType,
                                           const uint8 *payload,
                                           uint16 payloadLength)
{
    uint16 frameLength;
    uint8 record[DOIP_TLS_MAX_RECORD];
    uint16 recordLen = 0U;
    Std_ReturnType ret;

    if (payloadLength > DOIP_MAX_PAYLOAD) {
        return E_NOT_OK;
    }
    frameLength = DoIP_BuildDoipFrame(DoIP_TxBuffer, payloadType, payload,
                                      payloadLength);
    if ((isUdp == FALSE) && (DoIP_TlsEnabled != FALSE) &&
        (connection < DOIP_NUM_CONNECTIONS) &&
        (DoIP_Connections[connection].TlsState ==
         DOIP_TLS_STATE_ESTABLISHED)) {
        if (DoIP_TlsBuildAppRecord(connection, DoIP_TxBuffer, frameLength,
                                   record, (uint16)sizeof(record),
                                   &recordLen) != E_OK) {
            return E_NOT_OK;
        }
        {
            uint16 k;

            for (k = 0U; k < recordLen; ++k) {
                DoIP_TlsLastTxRecord[k] = record[k];
            }
            DoIP_TlsLastTxRecordLength = recordLen;
        }
        ret = DoIP_SendRawFrame(pduId, record, recordLen, FALSE);
        if (ret == E_OK) {
            ++DoIP_Statistics.TlsRecordsEncrypted;
            ++DoIP_Connections[connection].TlsTxSeq;
        }
        return ret;
    }
    return DoIP_SendRawFrame(pduId, DoIP_TxBuffer, frameLength, isUdp);
}

static Std_ReturnType DoIP_SendFrameOn(uint8 pduId, boolean isUdp,
                                       uint16 payloadType,
                                       const uint8 *payload,
                                       uint16 payloadLength)
{
    return DoIP_SendFrameOnConn(0U, pduId, isUdp, payloadType, payload,
                                payloadLength);
}

static Std_ReturnType DoIP_SendFrame(uint8 connection, uint16 payloadType,
                                     const uint8 *payload, uint16 payloadLength)
{
    if (DoIP_LastRxPdu == DOIP_UDP_PDU_ID) {
        return DoIP_SendFrameOn((uint8)DOIP_UDP_PDU_ID, TRUE, payloadType,
                                payload, payloadLength);
    }
    return DoIP_SendFrameOnConn(connection, (uint8)DOIP_PDU_ID, FALSE,
                                payloadType, payload, payloadLength);
}

static void DoIP_BuildVehicleIdentification(uint8 *payload)
{
    uint8 i;

    (void)BswVin_Get(payload);
    DoIP_WriteBe16(&payload[17], DOIP_LOGICAL_ADDRESS_ENTITY);
    for (i = 0U; i < 6U; ++i) {
        payload[19U + i] = DoIP_EntityId[i];
        payload[25U + i] = DoIP_GroupId[i];
    }
    payload[31] = 0x00U;
}

static Std_ReturnType DoIP_SendVehicleIdentification(uint8 connection)
{
    ++DoIP_Statistics.VehicleIdentifications;
    DoIP_BuildVehicleIdentification(DoIP_PayloadBuffer);
    return DoIP_SendFrame(connection, DOIP_PT_VEHICLE_ANNOUNCEMENT,
                          DoIP_PayloadBuffer, 32U);
}

static Std_ReturnType DoIP_SendRoutingActivationResponse(uint8 connection,
                                                         uint16 testerAddress,
                                                         uint8 responseCode)
{
    uint8 i;

    DoIP_WriteBe16(&DoIP_PayloadBuffer[0], testerAddress);
    DoIP_WriteBe16(&DoIP_PayloadBuffer[2], DOIP_LOGICAL_ADDRESS_ENTITY);
    DoIP_PayloadBuffer[4] = responseCode;
    for (i = 0U; i < 8U; ++i) {
        DoIP_PayloadBuffer[5U + i] = 0x00U;
    }
    return DoIP_SendFrame(connection, DOIP_PT_ROUTING_ACTIVATION_RESPONSE,
                          DoIP_PayloadBuffer, 13U);
}

static Std_ReturnType DoIP_SendDiagnosticAck(uint8 connection,
                                             uint16 testerAddress, uint8 ackCode)
{
    Std_ReturnType ret;

    DoIP_WriteBe16(&DoIP_PayloadBuffer[0], testerAddress);
    DoIP_WriteBe16(&DoIP_PayloadBuffer[2], DOIP_LOGICAL_ADDRESS_ENTITY);
    DoIP_PayloadBuffer[4] = ackCode;
    ret = DoIP_SendFrame(connection, DOIP_PT_DIAGNOSTIC_ACK,
                         DoIP_PayloadBuffer, 5U);
    if (ret == E_OK) {
        ++DoIP_Statistics.Acks;
    }
    return ret;
}

static Std_ReturnType DoIP_SendDiagnosticNack(uint8 connection,
                                              uint16 testerAddress,
                                              uint8 nackCode)
{
    Std_ReturnType ret;

    DoIP_WriteBe16(&DoIP_PayloadBuffer[0], testerAddress);
    DoIP_WriteBe16(&DoIP_PayloadBuffer[2], DOIP_LOGICAL_ADDRESS_ENTITY);
    DoIP_PayloadBuffer[4] = nackCode;
    ret = DoIP_SendFrame(connection, DOIP_PT_DIAGNOSTIC_NACK,
                         DoIP_PayloadBuffer, 5U);
    if (ret == E_OK) {
        ++DoIP_Statistics.Nacks;
    }
    return ret;
}

static Std_ReturnType DoIP_SendGenericNack(uint8 connection, uint8 nackCode)
{
    Std_ReturnType ret;

    DoIP_PayloadBuffer[0] = nackCode;
    ret = DoIP_SendFrame(connection, DOIP_PT_GENERIC_NACK,
                         DoIP_PayloadBuffer, 1U);
    if (ret == E_OK) {
        ++DoIP_Statistics.Nacks;
    }
    return ret;
}

static uint8 DoIP_ResolveConnection(PduIdType pduId)
{
    uint8 i;

    if (pduId < (PduIdType)DOIP_NUM_CONNECTIONS) {
        return (uint8)pduId;
    }
    for (i = 0U; i < DOIP_NUM_CONNECTIONS; ++i) {
        if (DoIP_Connections[i].State == DOIP_CONNECTION_STATE_ACTIVE) {
            return i;
        }
    }
    return DOIP_CONNECTION_INVALID;
}

static boolean DoIP_VinMatches(const uint8 *vin)
{
    uint8 current[DOIP_VIN_LENGTH];
    uint8 i;

    if (BswVin_Get(current) != E_OK) {
        return FALSE;
    }
    for (i = 0U; i < DOIP_VIN_LENGTH; ++i) {
        if (vin[i] != current[i]) {
            return FALSE;
        }
    }
    return TRUE;
}

static void DoIP_CloseConnection(DoIP_ConnectionType *connection)
{
    connection->State = DOIP_CONNECTION_STATE_CLOSED;
    connection->TesterAddress = 0U;
    connection->InactivityTimer = 0UL;
    connection->RoutingActivated = FALSE;
    connection->TlsState = DOIP_TLS_STATE_DISABLED;
    connection->TlsTxSeq = 0UL;
    connection->TlsRxSeq = 0UL;
    connection->RxLength = 0U;
    connection->TlsRxLength = 0U;
    (void)memset(connection->TlsSessionKey, 0,
                 sizeof(connection->TlsSessionKey));
}

static void DoIP_HandleRoutingActivation(uint8 connection, const uint8 *payload,
                                         uint16 payloadLength)
{
    DoIP_ConnectionType *context = &DoIP_Connections[connection];
    uint16 testerAddress;
    uint8 activationType = 0U;
    uint8 responseCode = DOIP_RA_SUCCESS;

    ++DoIP_Statistics.RoutingActivations;
    if (payloadLength < 2U) {
        (void)DoIP_SendRoutingActivationResponse(connection,
                                                 DOIP_LOGICAL_ADDRESS_TESTER,
                                                 DOIP_RA_UNKNOWN_SOURCE);
        return;
    }
    testerAddress = DoIP_ReadBe16(payload);
    if (payloadLength >= 3U) {
        activationType = payload[2];
    }
    if ((testerAddress == 0U) || (testerAddress == 0xFFFFU)) {
        responseCode = DOIP_RA_UNKNOWN_SOURCE;
    } else if ((DoIP_TlsEnabled != FALSE) &&
               (context->TlsState != DOIP_TLS_STATE_ESTABLISHED)) {
        responseCode = DOIP_RA_TLS_REQUIRED;
    } else if ((activationType != 0x00U) && (activationType != 0xE0U)) {
        responseCode = DOIP_RA_UNSUPPORTED_ACTIVATION_TYPE;
    } else {
        context->TesterAddress = testerAddress;
        context->RoutingActivated = TRUE;
        context->State = DOIP_CONNECTION_STATE_ACTIVE;
        context->InactivityTimer = 0UL;
    }
    (void)DoIP_SendRoutingActivationResponse(connection, testerAddress,
                                             responseCode);
}

static void DoIP_HandleDiagnostic(uint8 connection, const uint8 *payload,
                                  uint16 payloadLength)
{
    DoIP_ConnectionType *context = &DoIP_Connections[connection];
    PduInfoType udsInfo;
    uint16 testerAddress;
    uint16 entityAddress;

    if (payloadLength < 5U) {
        (void)DoIP_SendGenericNack(connection, DOIP_NACK_INCORRECT_FORMAT);
        return;
    }
    testerAddress = DoIP_ReadBe16(payload);
    entityAddress = DoIP_ReadBe16(&payload[2]);
    if ((testerAddress == 0U) || (testerAddress == 0xFFFFU)) {
        (void)DoIP_SendDiagnosticNack(connection, testerAddress,
                                      DOIP_DIAG_NACK_INVALID_SOURCE);
        return;
    }
    if (entityAddress != DOIP_LOGICAL_ADDRESS_ENTITY) {
        (void)DoIP_SendDiagnosticNack(connection, testerAddress,
                                      DOIP_DIAG_NACK_UNKNOWN_TARGET);
        return;
    }
    if ((payloadLength - 4U) > (uint16)(DOIP_MAX_PAYLOAD - 4U)) {
        (void)DoIP_SendDiagnosticNack(connection, testerAddress,
                                      DOIP_DIAG_NACK_TOO_LARGE);
        return;
    }
    if ((context->RoutingActivated == FALSE) ||
        (context->State != DOIP_CONNECTION_STATE_ACTIVE)) {
        (void)DoIP_SendDiagnosticNack(connection, testerAddress,
                                      DOIP_DIAG_NACK_INVALID_SOURCE);
        return;
    }

    ++DoIP_Statistics.DiagnosticMessages;
    context->InactivityTimer = 0UL;

    (void)DoIP_SendDiagnosticAck(connection, testerAddress, 0x00U);
    udsInfo.SduDataPtr = (uint8 *)&payload[4];
    udsInfo.SduMetaDataPtr = NULL_PTR;
    udsInfo.SduLength = (PduLengthType)(payloadLength - 4U);
    Dcm_RxIndication((PduIdType)(DOIP_DCM_RX_PDU_BASE + (PduIdType)connection),
                     &udsInfo);
}

void DoIP_Init(void)
{
    uint8 i;

    SoAd_Init();

    for (i = 0U; i < DOIP_NUM_CONNECTIONS; ++i) {
        DoIP_Connections[i].State = DOIP_CONNECTION_STATE_CLOSED;
        DoIP_Connections[i].TesterAddress = 0U;
        DoIP_Connections[i].InactivityTimer = 0UL;
        DoIP_Connections[i].RoutingActivated = FALSE;
        DoIP_Connections[i].TlsEnabled = FALSE;
        DoIP_Connections[i].TlsState = DOIP_TLS_STATE_DISABLED;
        DoIP_Connections[i].TlsTxSeq = 0UL;
        DoIP_Connections[i].TlsRxSeq = 0UL;
        DoIP_Connections[i].RxLength = 0U;
        DoIP_Connections[i].TlsRxLength = 0U;
        (void)memset(DoIP_Connections[i].TlsClientRandom, 0, 16U);
        (void)memset(DoIP_Connections[i].TlsServerRandom, 0, 16U);
        (void)memset(DoIP_Connections[i].TlsSessionKey, 0, 16U);
    }
    for (i = 0U; i < DOIP_QUEUE_DEPTH; ++i) {
        DoIP_Queue[i].Length = 0U;
        DoIP_Queue[i].Used = FALSE;
        DoIP_QueuePdu[i] = (uint8)DOIP_PDU_ID;
        DoIP_QueueUdp[i] = FALSE;
    }
    DoIP_Statistics.RxFrames = 0UL;
    DoIP_Statistics.TxFrames = 0UL;
    DoIP_Statistics.VehicleIdentifications = 0UL;
    DoIP_Statistics.RoutingActivations = 0UL;
    DoIP_Statistics.DiagnosticMessages = 0UL;
    DoIP_Statistics.Acks = 0UL;
    DoIP_Statistics.Nacks = 0UL;
    DoIP_Statistics.AliveChecks = 0UL;
    DoIP_Statistics.Timeouts = 0UL;
    DoIP_Statistics.StreamFrames = 0UL;
    DoIP_Statistics.StreamDropped = 0UL;
    DoIP_Statistics.TlsHandshakes = 0UL;
    DoIP_Statistics.TlsFailures = 0UL;
    DoIP_Statistics.TlsRecordsEncrypted = 0UL;
    DoIP_Statistics.TlsRecordsDecrypted = 0UL;
    DoIP_InactivityTimeout = DOIP_INACTIVITY_TIMEOUT;
    DoIP_TlsEnabled = FALSE;
    DoIP_TlsProfileValid = FALSE;
    DoIP_TlsCryptoReady = FALSE;
    (void)memset(&DoIP_TlsProfile, 0, sizeof(DoIP_TlsProfile));
#if (BSW_CFG_DOIP_TLS_ENABLE == STD_ON)
    {
        uint8 k;
        static const uint8 testPsk[16] = {
            0x30U, 0x31U, 0x32U, 0x33U, 0x34U, 0x35U, 0x36U, 0x37U,
            0x38U, 0x39U, 0x41U, 0x42U, 0x43U, 0x44U, 0x45U, 0x46U
        };

        for (k = 0U; k < 8U; ++k) {
            DoIP_TlsProfile.ServerCert[k] = (uint8)(0x40U + k);
            DoIP_TlsProfile.ClientCert[k] = (uint8)(0x50U + k);
        }
        DoIP_TlsProfile.ServerCertLen = 8U;
        DoIP_TlsProfile.ClientCertLen = 8U;
        DoIP_TlsProfile.PskLen = 16U;
        (void)memcpy(DoIP_TlsProfile.Psk, testPsk, 16U);
        DoIP_TlsProfile.RequireClientCert = TRUE;
        DoIP_TlsProfileValid = TRUE;
    }
#endif
    DoIP_TlsLastHandshakeLength = 0U;
    DoIP_TlsLastTxRecordLength = 0U;
    DoIP_LastRxPdu = DOIP_PDU_ID;
    DoIP_PowerMode = DOIP_POWER_MODE_READY;
    DoIP_Initialized = TRUE;
    (void)SoAd_RegisterRxHandler(DOIP_PDU_ID, DoIP_RxIndication);
    (void)SoAd_RegisterRxHandler(DOIP_UDP_PDU_ID, DoIP_RxIndication);
}

void DoIP_MainFunction(void)
{
    uint8 i;

    if (DoIP_Initialized == FALSE) {
        return;
    }

    for (i = 0U; i < DOIP_NUM_CONNECTIONS; ++i) {
        if (DoIP_Connections[i].State != DOIP_CONNECTION_STATE_ACTIVE) {
            continue;
        }
        if (DoIP_Connections[i].InactivityTimer < DoIP_InactivityTimeout) {
            ++DoIP_Connections[i].InactivityTimer;
        }
        if (DoIP_Connections[i].InactivityTimer >= DoIP_InactivityTimeout) {
            DoIP_CloseConnection(&DoIP_Connections[i]);
            ++DoIP_Statistics.Timeouts;
            (void)SoAd_CloseConnection(DOIP_PDU_ID);
        }
    }

    for (i = 0U; i < DOIP_QUEUE_DEPTH; ++i) {
        if (DoIP_Queue[i].Used == FALSE) {
            continue;
        }
        if (DoIP_TransmitRawPdu(DoIP_QueuePdu[i], DoIP_Queue[i].Data,
                                DoIP_Queue[i].Length,
                                DoIP_QueueUdp[i]) != E_OK) {
            break;
        }
        DoIP_Queue[i].Used = FALSE;
    }
}

Std_ReturnType DoIP_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 connection;
    uint16 testerAddress;
    uint16 payloadLength;
    uint16 i;

    if (DoIP_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((PduInfoPtr->SduLength == 0U) ||
        (PduInfoPtr->SduLength > (uint16)(DOIP_MAX_PAYLOAD - 4U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    connection = DoIP_ResolveConnection(TxPduId);
    if (connection >= DOIP_NUM_CONNECTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    testerAddress = DoIP_Connections[connection].TesterAddress;
    if (testerAddress == 0U) {
        testerAddress = DOIP_LOGICAL_ADDRESS_TESTER;
    }

    DoIP_WriteBe16(&DoIP_PayloadBuffer[0], testerAddress);
    DoIP_WriteBe16(&DoIP_PayloadBuffer[2], DOIP_LOGICAL_ADDRESS_ENTITY);
    for (i = 0U; i < PduInfoPtr->SduLength; ++i) {
        DoIP_PayloadBuffer[4U + i] = PduInfoPtr->SduDataPtr[i];
    }
    payloadLength = (uint16)(4U + PduInfoPtr->SduLength);
    DoIP_LastRxPdu = DOIP_PDU_ID;
    if (DoIP_Connections[connection].State == DOIP_CONNECTION_STATE_ACTIVE) {
        DoIP_Connections[connection].InactivityTimer = 0UL;
    }
    return DoIP_SendFrameOnConn(connection, (uint8)DOIP_PDU_ID, FALSE,
                                DOIP_PT_DIAGNOSTIC_MESSAGE,
                                DoIP_PayloadBuffer, payloadLength);
}

static void DoIP_HandleFrame(uint8 connection, boolean isUdp,
                             const uint8 *frame, uint16 frameLength)
{
    const uint8 *payload;
    uint32 payloadLength;
    uint16 payloadType;
    uint16 payloadSize;
    uint16 i;

    if ((frame == NULL_PTR) || (frameLength < DOIP_HEADER_LENGTH)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_LENGTH);
        return;
    }
    if ((frame[0] != DOIP_PROTOCOL_VERSION) ||
        (frame[1] != DOIP_INVERSE_PROTOCOL_VERSION)) {
        return;
    }
    payloadType = DoIP_ReadBe16(&frame[2]);
    payloadLength = DoIP_ReadBe32(&frame[4]);
    if ((payloadLength > (uint32)DOIP_MAX_PAYLOAD) ||
        ((payloadLength + (uint32)DOIP_HEADER_LENGTH) >
         (uint32)frameLength)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_LENGTH);
        return;
    }
    ++DoIP_Statistics.RxFrames;
    if (isUdp == FALSE) {
        DoIP_Connections[connection].InactivityTimer = 0UL;
    }
    payload = &frame[DOIP_HEADER_LENGTH];
    payloadSize = (uint16)payloadLength;

    switch (payloadType) {
    case DOIP_PT_VEHICLE_ID_REQUEST:
        (void)DoIP_SendVehicleIdentification(connection);
        break;

    case DOIP_PT_VEHICLE_ID_REQUEST_EID:
        if (payloadSize >= 6U) {
            (void)DoIP_SendVehicleIdentification(connection);
        } else {
            (void)DoIP_SendGenericNack(connection,
                                       DOIP_NACK_INCORRECT_FORMAT);
        }
        break;

    case DOIP_PT_VEHICLE_ID_REQUEST_VIN:
        if ((payloadSize >= DOIP_VIN_LENGTH) &&
            (DoIP_VinMatches(payload) == TRUE)) {
            (void)DoIP_SendVehicleIdentification(connection);
        }
        break;

    case DOIP_PT_ROUTING_ACTIVATION_REQUEST:
        DoIP_HandleRoutingActivation(connection, payload, payloadSize);
        break;

    case DOIP_PT_ALIVE_CHECK_REQUEST:
        ++DoIP_Statistics.AliveChecks;
        DoIP_WriteBe16(&DoIP_PayloadBuffer[0], DOIP_LOGICAL_ADDRESS_ENTITY);
        (void)DoIP_SendFrame(connection, DOIP_PT_ALIVE_CHECK_RESPONSE,
                             DoIP_PayloadBuffer, 2U);
        break;

    case DOIP_PT_ENTITY_STATUS_REQUEST:
    {
        uint8 openSockets = 0U;

        for (i = 0U; i < DOIP_NUM_CONNECTIONS; ++i) {
            if (DoIP_Connections[i].State == DOIP_CONNECTION_STATE_ACTIVE) {
                ++openSockets;
            }
        }
        DoIP_PayloadBuffer[0] = 0x00U;
        DoIP_PayloadBuffer[1] = (uint8)DOIP_NUM_CONNECTIONS;
        DoIP_PayloadBuffer[2] = openSockets;
        DoIP_WriteBe32(&DoIP_PayloadBuffer[3], 0x00001000UL);
        (void)DoIP_SendFrame(connection, DOIP_PT_ENTITY_STATUS_RESPONSE,
                             DoIP_PayloadBuffer, 7U);
        break;
    }

    case DOIP_PT_POWER_MODE_INFO_REQUEST:
        DoIP_PayloadBuffer[0] = DoIP_PowerMode;
        (void)DoIP_SendFrame(connection, DOIP_PT_POWER_MODE_INFO_RESPONSE,
                             DoIP_PayloadBuffer, 1U);
        break;

    case DOIP_PT_DIAGNOSTIC_MESSAGE:
        if (isUdp == TRUE) {
            (void)DoIP_SendGenericNack(connection, DOIP_NACK_INCORRECT_FORMAT);
        } else {
            DoIP_HandleDiagnostic(connection, payload, payloadSize);
        }
        break;

    default:
        (void)DoIP_SendGenericNack(connection, DOIP_NACK_INCORRECT_FORMAT);
        break;
    }
}

static void DoIP_ProcessStream(uint8 connection, const uint8 *data,
                               uint16 len)
{
    DoIP_ConnectionType *ctx;
    uint16 offset = 0U;

    if ((DoIP_Initialized == FALSE) ||
        (connection >= DOIP_NUM_CONNECTIONS) || (data == NULL_PTR)) {
        return;
    }
    ctx = &DoIP_Connections[connection];
    while (offset < len) {
        uint16 chunk;
        uint16 space;

        space = (uint16)(DOIP_STREAM_BUFFER_SIZE - ctx->RxLength);
        if (space == 0U) {
            ++DoIP_Statistics.StreamDropped;
            ctx->RxLength = 0U;
            return;
        }
        chunk = (uint16)(len - offset);
        if (chunk > space) {
            chunk = space;
        }
        (void)memcpy(&ctx->RxBuffer[ctx->RxLength], &data[offset], chunk);
        ctx->RxLength = (uint16)(ctx->RxLength + chunk);
        offset = (uint16)(offset + chunk);

        while (ctx->RxLength >= DOIP_HEADER_LENGTH) {
            uint32 payloadLen;
            uint16 total;

            if ((ctx->RxBuffer[0] != DOIP_PROTOCOL_VERSION) ||
                (ctx->RxBuffer[1] != DOIP_INVERSE_PROTOCOL_VERSION)) {
                ++DoIP_Statistics.StreamDropped;
                ctx->RxLength = 0U;
                return;
            }
            payloadLen = DoIP_ReadBe32(&ctx->RxBuffer[4]);
            if (payloadLen > (uint32)DOIP_MAX_PAYLOAD) {
                ++DoIP_Statistics.StreamDropped;
                ctx->RxLength = 0U;
                return;
            }
            total = (uint16)(DOIP_HEADER_LENGTH + payloadLen);
            if (ctx->RxLength < total) {
                break;
            }
            DoIP_HandleFrame(connection, FALSE, ctx->RxBuffer, total);
            ++DoIP_Statistics.StreamFrames;
            if (ctx->RxLength > total) {
                (void)memmove(ctx->RxBuffer, &ctx->RxBuffer[total],
                              (size_t)(ctx->RxLength - total));
            }
            ctx->RxLength = (uint16)(ctx->RxLength - total);
        }
    }
}

void DoIP_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if (DoIP_Initialized == FALSE) {
        return;
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (RxPduId == DOIP_UDP_PDU_ID) {
        DoIP_LastRxPdu = DOIP_UDP_PDU_ID;
        DoIP_HandleFrame(0U, TRUE, PduInfoPtr->SduDataPtr,
                         PduInfoPtr->SduLength);
    } else if (RxPduId == DOIP_PDU_ID) {
        DoIP_LastRxPdu = DOIP_PDU_ID;
        DoIP_TcpRxIndication(0U, PduInfoPtr->SduDataPtr,
                             PduInfoPtr->SduLength);
    } else if (RxPduId < (PduIdType)DOIP_NUM_CONNECTIONS) {
        DoIP_LastRxPdu = DOIP_PDU_ID;
        DoIP_HandleFrame((uint8)RxPduId, FALSE, PduInfoPtr->SduDataPtr,
                         PduInfoPtr->SduLength);
    } else {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_ID);
    }
}

/*==============================================================================
 * TLS 记录层与握手（AES-CTR + AES-CMAC，经 Crypto/KeyM 执行）
 *============================================================================*/
static void DoIP_TlsEnsureCrypto(void)
{
    if (DoIP_TlsCryptoReady == FALSE) {
        Crypto_Init();
        KeyM_Init();
        DoIP_TlsCryptoReady = TRUE;
    }
}

static void DoIP_TlsHashParts(const uint8 *Part1, uint16 Len1,
                              const uint8 *Part2, uint16 Len2,
                              const uint8 *Part3, uint16 Len3,
                              const uint8 *Part4, uint16 Len4,
                              uint8 *Digest)
{
    uint8 buffer[128];
    uint32 digestLen = CRYPTO_SHA256_LEN;
    uint16 pos = 0U;

    DoIP_TlsEnsureCrypto();

    if (Len1 > 0U) {
        (void)memcpy(&buffer[pos], Part1, Len1);
        pos = (uint16)(pos + Len1);
    }
    if (Len2 > 0U) {
        (void)memcpy(&buffer[pos], Part2, Len2);
        pos = (uint16)(pos + Len2);
    }
    if (Len3 > 0U) {
        (void)memcpy(&buffer[pos], Part3, Len3);
        pos = (uint16)(pos + Len3);
    }
    if (Len4 > 0U) {
        (void)memcpy(&buffer[pos], Part4, Len4);
        pos = (uint16)(pos + Len4);
    }
    (void)Crypto_Hash(buffer, (uint32)pos, Digest, &digestLen);
}

static void DoIP_TlsDeriveKey(const uint8 *SessionKey, uint32 Sequence,
                              uint8 *RecordKey)
{
    uint8 seqBytes[4];
    uint8 digest[CRYPTO_SHA256_LEN];
    uint32 digestLen = CRYPTO_SHA256_LEN;
    uint8 buffer[20];

    DoIP_WriteBe32(seqBytes, Sequence);
    (void)memcpy(buffer, SessionKey, 16U);
    (void)memcpy(&buffer[16], seqBytes, 4U);
    (void)Crypto_Hash(buffer, 20U, digest, &digestLen);
    (void)memcpy(RecordKey, digest, 16U);
}

static void DoIP_TlsComputeConfirm(const uint8 *Psk, uint8 PskLen,
                                   const uint8 *ClientRandom,
                                   const uint8 *ServerRandom, uint8 *Out)
{
    static const uint8 label[4] = { (uint8)'C', (uint8)'O', (uint8)'N',
                                    (uint8)'F' };
    uint8 digest[CRYPTO_SHA256_LEN];
    uint32 digestLen = CRYPTO_SHA256_LEN;
    uint8 buffer[96];
    uint16 pos = 0U;

    (void)memcpy(&buffer[pos], Psk, PskLen);
    pos = (uint16)(pos + PskLen);
    (void)memcpy(&buffer[pos], ClientRandom, 16U);
    pos = (uint16)(pos + 16U);
    (void)memcpy(&buffer[pos], ServerRandom, 16U);
    pos = (uint16)(pos + 16U);
    (void)memcpy(&buffer[pos], label, 4U);
    pos = (uint16)(pos + 4U);
    (void)Crypto_Hash(buffer, (uint32)pos, digest, &digestLen);
    (void)memcpy(Out, digest, 32U);
}

static void DoIP_TlsComputeSessionKey(const uint8 *Psk, uint8 PskLen,
                                      const uint8 *ClientRandom,
                                      const uint8 *ServerRandom, uint8 *Out)
{
    static const uint8 label[4] = { (uint8)'K', (uint8)'E', (uint8)'Y',
                                    (uint8)'!' };
    uint8 digest[CRYPTO_SHA256_LEN];
    uint32 digestLen = CRYPTO_SHA256_LEN;
    uint8 buffer[96];
    uint16 pos = 0U;

    (void)memcpy(&buffer[pos], Psk, PskLen);
    pos = (uint16)(pos + PskLen);
    (void)memcpy(&buffer[pos], ClientRandom, 16U);
    pos = (uint16)(pos + 16U);
    (void)memcpy(&buffer[pos], ServerRandom, 16U);
    pos = (uint16)(pos + 16U);
    (void)memcpy(&buffer[pos], label, 4U);
    pos = (uint16)(pos + 4U);
    (void)Crypto_Hash(buffer, (uint32)pos, digest, &digestLen);
    (void)memcpy(Out, digest, 16U);
}

static Std_ReturnType DoIP_TlsSendRaw(uint8 connection, const uint8 *record,
                                      uint16 recordLen, boolean Handshake)
{
    uint16 i;
    Std_ReturnType ret;

    if ((record == NULL_PTR) || (recordLen == 0U) ||
        (recordLen > DOIP_TLS_MAX_RECORD)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < recordLen; ++i) {
        DoIP_TlsLastTxRecord[i] = record[i];
    }
    DoIP_TlsLastTxRecordLength = recordLen;
    if (Handshake != FALSE) {
        for (i = 0U; i < recordLen; ++i) {
            DoIP_TlsLastHandshake[i] = record[i];
        }
        DoIP_TlsLastHandshakeLength = recordLen;
    }
    (void)connection;
    ret = DoIP_SendRawFrame((uint8)DOIP_PDU_ID, record, recordLen, FALSE);
    return ret;
}

static void DoIP_TlsSendAlert(uint8 connection, uint8 desc)
{
    uint8 record[7];

    record[0] = 0x15U;
    record[1] = 0x03U;
    record[2] = 0x03U;
    record[3] = 0x00U;
    record[4] = 0x02U;
    record[5] = 0x02U;
    record[6] = desc;
    (void)DoIP_TlsSendRaw(connection, record, 7U, FALSE);
    ++DoIP_Statistics.TlsFailures;
    DoIP_Connections[connection].TlsState = DOIP_TLS_STATE_FAILED;
}

static Std_ReturnType DoIP_TlsBuildAppRecordWithKey(const uint8 *SessionKey,
                                                    uint32 Sequence,
                                                    const uint8 *Plain,
                                                    uint16 PlainLen,
                                                    uint8 *Record,
                                                    uint16 Capacity,
                                                    uint16 *RecordLen)
{
    uint8 recordKey[16];
    uint8 cipher[DOIP_MAX_FRAME];
    uint8 tag[CRYPTO_AES_CMAC_LEN];
    uint32 tagLen = CRYPTO_AES_CMAC_LEN;
    uint16 payloadLen;
    uint16 i;

    if ((SessionKey == NULL_PTR) || (Plain == NULL_PTR) ||
        (Record == NULL_PTR) || (RecordLen == NULL_PTR) ||
        (PlainLen > (uint16)(DOIP_TLS_MAX_RECORD - 25U)) ||
        (Capacity < (uint16)(PlainLen + 25U))) {
        return E_NOT_OK;
    }
    payloadLen = (uint16)(4U + PlainLen + 16U);
    DoIP_TlsEnsureCrypto();
    DoIP_TlsDeriveKey(SessionKey, Sequence, recordKey);
    if (KeyM_SetKey(DOIP_TLS_KEY_SLOT, recordKey, 16U) != E_OK) {
        return E_NOT_OK;
    }
    if (Crypto_Encrypt(DOIP_TLS_KEY_SLOT, Plain, PlainLen, cipher) != E_OK) {
        return E_NOT_OK;
    }
    if (Crypto_MacGenerate(DOIP_TLS_KEY_SLOT, cipher, PlainLen, tag,
                           &tagLen) != E_OK) {
        return E_NOT_OK;
    }
    Record[0] = 0x17U;
    Record[1] = 0x03U;
    Record[2] = 0x03U;
    DoIP_WriteBe16(&Record[3], payloadLen);
    DoIP_WriteBe32(&Record[5], Sequence);
    for (i = 0U; i < PlainLen; ++i) {
        Record[9U + i] = cipher[i];
    }
    for (i = 0U; i < 16U; ++i) {
        Record[9U + PlainLen + i] = tag[i];
    }
    *RecordLen = (uint16)(5U + payloadLen);
    return E_OK;
}

static Std_ReturnType DoIP_TlsBuildAppRecord(uint8 connection,
                                             const uint8 *plain,
                                             uint16 plainLen,
                                             uint8 *record,
                                             uint16 capacity,
                                             uint16 *recordLen)
{
    if ((connection >= DOIP_NUM_CONNECTIONS) || (recordLen == NULL_PTR)) {
        return E_NOT_OK;
    }
    return DoIP_TlsBuildAppRecordWithKey(
        DoIP_Connections[connection].TlsSessionKey,
        DoIP_Connections[connection].TlsTxSeq, plain, plainLen, record,
        capacity, recordLen);
}

static void DoIP_TlsSendServerFlight(uint8 connection)
{
    DoIP_ConnectionType *ctx = &DoIP_Connections[connection];
    uint8 hs[160];
    uint8 record[DOIP_TLS_MAX_RECORD];
    uint16 pos = 0U;
    uint16 bodyStart;
    uint8 certLen = DoIP_TlsProfile.ServerCertLen;
    uint16 i;

    (void)memset(hs, 0, sizeof(hs));
    /* ServerHello: type 2, len 18, version 0x0303, random 16 */
    hs[pos] = 0x02U;
    hs[pos + 1U] = 0x00U;
    hs[pos + 2U] = 0x00U;
    hs[pos + 3U] = 18U;
    pos = (uint16)(pos + 4U);
    hs[pos] = 0x03U;
    hs[pos + 1U] = 0x03U;
    pos = (uint16)(pos + 2U);
    for (i = 0U; i < 16U; ++i) {
        hs[pos + i] = ctx->TlsServerRandom[i];
    }
    pos = (uint16)(pos + 16U);
    /* Certificate: type 11, len 3 + cert */
    hs[pos] = 0x0BU;
    hs[pos + 1U] = 0x00U;
    hs[pos + 2U] = 0x00U;
    hs[pos + 3U] = (uint8)(3U + certLen);
    pos = (uint16)(pos + 4U);
    bodyStart = pos;
    hs[pos] = 0x00U;
    hs[pos + 1U] = certLen;
    pos = (uint16)(pos + 2U);
    for (i = 0U; i < certLen; ++i) {
        hs[pos + i] = DoIP_TlsProfile.ServerCert[i];
    }
    pos = (uint16)(pos + certLen);
    (void)bodyStart;
    /* ServerHelloDone: type 14, len 0 */
    hs[pos] = 0x0EU;
    hs[pos + 1U] = 0x00U;
    hs[pos + 2U] = 0x00U;
    hs[pos + 3U] = 0x00U;
    pos = (uint16)(pos + 4U);

    record[0] = 0x16U;
    record[1] = 0x03U;
    record[2] = 0x03U;
    DoIP_WriteBe16(&record[3], pos);
    (void)memcpy(&record[5], hs, pos);
    (void)DoIP_TlsSendRaw(connection, record, (uint16)(5U + pos), TRUE);
}

static Std_ReturnType DoIP_TlsFeedRecord(uint8 connection, const uint8 *record,
                                         uint16 recordLen)
{
    DoIP_ConnectionType *ctx = &DoIP_Connections[connection];
    uint8 type;
    uint16 length;
    uint16 pos;

    if ((recordLen < 5U) || (record[0] > 0x17U) ||
        (record[1] != 0x03U) || (record[2] != 0x03U)) {
        return E_NOT_OK;
    }
    type = record[0];
    length = DoIP_ReadBe16(&record[3]);
    if ((uint16)(length + 5U) != recordLen) {
        return E_NOT_OK;
    }

    if (type == 0x15U) {
        ++DoIP_Statistics.TlsFailures;
        ctx->TlsState = DOIP_TLS_STATE_FAILED;
        return E_NOT_OK;
    }
    if (type == 0x16U) {
        pos = 5U;
        while ((uint16)(pos + 4U) <= recordLen) {
            uint8 hsType = record[pos];
            uint32 hsLen = ((uint32)record[pos + 1U] << 16U) |
                           ((uint32)record[pos + 2U] << 8U) |
                           (uint32)record[pos + 3U];
            const uint8 *body = &record[pos + 4U];

            if ((uint32)pos + 4UL + hsLen > (uint32)recordLen) {
                return E_NOT_OK;
            }
            if ((hsType == 0x01U) && (hsLen >= 19UL)) {
                uint8 certLen;

                if (ctx->TlsState != DOIP_TLS_STATE_WAIT_CLIENT_HELLO) {
                    /* 重复 ClientHello 忽略。 */
                } else if ((body[0] != 0x03U) || (body[1] != 0x03U)) {
                    DoIP_TlsSendAlert(connection, 0x46U);
                    return E_NOT_OK;
                } else {
                    certLen = body[18];
                    if ((uint32)19U + (uint32)certLen > hsLen) {
                        DoIP_TlsSendAlert(connection, 0x32U);
                        return E_NOT_OK;
                    }
                    if ((DoIP_TlsProfile.RequireClientCert != FALSE) &&
                        ((certLen != DoIP_TlsProfile.ClientCertLen) ||
                         (memcmp(&body[19], DoIP_TlsProfile.ClientCert,
                                 (size_t)certLen) != 0))) {
                        DoIP_TlsSendAlert(connection, 0x2AU);
                        return E_NOT_OK;
                    }
                    (void)memcpy(ctx->TlsClientRandom, &body[2], 16U);
                    {
                        uint8 digest[CRYPTO_SHA256_LEN];

                        DoIP_TlsHashParts(ctx->TlsClientRandom, 16U,
                                          DoIP_TlsProfile.Psk,
                                          DoIP_TlsProfile.PskLen,
                                          (const uint8 *)"SRVR", 4U,
                                          NULL_PTR, 0U, digest);
                        (void)memcpy(ctx->TlsServerRandom, digest, 16U);
                    }
                    ctx->TlsState = DOIP_TLS_STATE_WAIT_CLIENT_KEY;
                    DoIP_TlsSendServerFlight(connection);
                }
            } else if (hsType == 0x10U) {
                uint8 expected[32];

                if (ctx->TlsState != DOIP_TLS_STATE_WAIT_CLIENT_KEY) {
                    return E_NOT_OK;
                }
                if (hsLen < 32UL) {
                    DoIP_TlsSendAlert(connection, 0x32U);
                    return E_NOT_OK;
                }
                DoIP_TlsComputeConfirm(DoIP_TlsProfile.Psk,
                                       DoIP_TlsProfile.PskLen,
                                       ctx->TlsClientRandom,
                                       ctx->TlsServerRandom, expected);
                if (memcmp(expected, body, 32U) != 0) {
                    DoIP_TlsSendAlert(connection, 0x28U);
                    return E_NOT_OK;
                }
                DoIP_TlsComputeSessionKey(DoIP_TlsProfile.Psk,
                                          DoIP_TlsProfile.PskLen,
                                          ctx->TlsClientRandom,
                                          ctx->TlsServerRandom,
                                          ctx->TlsSessionKey);
                ctx->TlsTxSeq = 0UL;
                ctx->TlsRxSeq = 0UL;
                ctx->TlsState = DOIP_TLS_STATE_ESTABLISHED;
                ++DoIP_Statistics.TlsHandshakes;
            } else {
                /* 其它握手消息忽略。 */
            }
            pos = (uint16)((uint32)pos + 4UL + hsLen);
        }
        return E_OK;
    }
    if (type == 0x17U) {
        uint8 recordKey[16];
        uint8 tag[CRYPTO_AES_CMAC_LEN];
        uint32 seq;
        uint16 cipherLen;
        static uint8 plainBuffer[DOIP_TLS_MAX_RECORD];

        if (ctx->TlsState != DOIP_TLS_STATE_ESTABLISHED) {
            return E_NOT_OK;
        }
        if (length < 20U) {
            return E_NOT_OK;
        }
        seq = DoIP_ReadBe32(&record[5]);
        if (seq != ctx->TlsRxSeq) {
            ++DoIP_Statistics.TlsFailures;
            return E_NOT_OK;
        }
        cipherLen = (uint16)(length - 20U);
        DoIP_TlsEnsureCrypto();
        DoIP_TlsDeriveKey(ctx->TlsSessionKey, seq, recordKey);
        if (KeyM_SetKey(DOIP_TLS_KEY_SLOT, recordKey, 16U) != E_OK) {
            return E_NOT_OK;
        }
        (void)memcpy(tag, &record[9U + cipherLen], 16U);
        if (Crypto_MacVerify(DOIP_TLS_KEY_SLOT, &record[9], cipherLen, tag,
                             16U) != E_OK) {
            ++DoIP_Statistics.TlsFailures;
            return E_NOT_OK;
        }
        if (Crypto_Decrypt(DOIP_TLS_KEY_SLOT, &record[9], cipherLen,
                           plainBuffer) != E_OK) {
            return E_NOT_OK;
        }
        ctx->TlsRxSeq = seq + 1UL;
        ++DoIP_Statistics.TlsRecordsDecrypted;
        DoIP_ProcessStream(connection, plainBuffer, cipherLen);
        return E_OK;
    }
    return E_NOT_OK;
}

static void DoIP_TlsFeedRaw(uint8 connection, const uint8 *data, uint16 len)
{
    DoIP_ConnectionType *ctx;
    uint16 offset = 0U;

    if ((connection >= DOIP_NUM_CONNECTIONS) || (data == NULL_PTR) ||
        (len == 0U)) {
        return;
    }
    ctx = &DoIP_Connections[connection];
    if (ctx->TlsState == DOIP_TLS_STATE_DISABLED) {
        ctx->TlsState = DOIP_TLS_STATE_WAIT_CLIENT_HELLO;
    }
    while (offset < len) {
        uint16 chunk;
        uint16 space = (uint16)(DOIP_TLS_RX_BUFFER_SIZE - ctx->TlsRxLength);

        if (space == 0U) {
            ++DoIP_Statistics.TlsFailures;
            ctx->TlsState = DOIP_TLS_STATE_FAILED;
            ctx->TlsRxLength = 0U;
            return;
        }
        chunk = (uint16)(len - offset);
        if (chunk > space) {
            chunk = space;
        }
        (void)memcpy(&ctx->TlsRxBuffer[ctx->TlsRxLength], &data[offset],
                     chunk);
        ctx->TlsRxLength = (uint16)(ctx->TlsRxLength + chunk);
        offset = (uint16)(offset + chunk);

        while ((ctx->TlsRxLength >= 5U) &&
               (ctx->TlsState != DOIP_TLS_STATE_FAILED)) {
            uint16 recLen = DoIP_ReadBe16(&ctx->TlsRxBuffer[3]);
            uint16 total = (uint16)(5U + recLen);

            if ((recLen + 5U) > DOIP_TLS_MAX_RECORD) {
                ++DoIP_Statistics.TlsFailures;
                ctx->TlsState = DOIP_TLS_STATE_FAILED;
                ctx->TlsRxLength = 0U;
                return;
            }
            if (ctx->TlsRxLength < total) {
                break;
            }
            (void)DoIP_TlsFeedRecord(connection, ctx->TlsRxBuffer, total);
            if (ctx->TlsRxLength > total) {
                (void)memmove(ctx->TlsRxBuffer,
                              &ctx->TlsRxBuffer[total],
                              (size_t)(ctx->TlsRxLength - total));
            }
            ctx->TlsRxLength = (uint16)(ctx->TlsRxLength - total);
        }
    }
}

Std_ReturnType DoIP_TlsSetProfile(const DoIP_TlsProfileType *Profile)
{
    if (Profile == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Profile->PskLen < 16U) || (Profile->PskLen > DOIP_TLS_PSK_MAX) ||
        (Profile->ServerCertLen > DOIP_TLS_CERT_MAX) ||
        (Profile->ClientCertLen > DOIP_TLS_CERT_MAX)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    DoIP_TlsProfile = *Profile;
    DoIP_TlsProfileValid = TRUE;
    KeyM_Init();
    Crypto_Init();
    DoIP_TlsCryptoReady = TRUE;
    return E_OK;
}

void DoIP_TlsClearProfile(void)
{
    DoIP_TlsProfileValid = FALSE;
    (void)memset(&DoIP_TlsProfile, 0, sizeof(DoIP_TlsProfile));
}

Std_ReturnType DoIP_TlsGetState(uint8 Connection, uint8 *State)
{
    if ((Connection >= DOIP_NUM_CONNECTIONS) || (State == NULL_PTR)) {
        return E_NOT_OK;
    }
    *State = DoIP_Connections[Connection].TlsState;
    return E_OK;
}

Std_ReturnType DoIP_TlsBuildClientHello(uint8 *Buffer, uint16 Capacity,
                                        uint16 *Length,
                                        const uint8 *ClientRandom,
                                        const uint8 *ClientCert,
                                        uint8 ClientCertLen)
{
    uint16 payloadLen;
    uint16 i;

    if ((Buffer == NULL_PTR) || (Length == NULL_PTR) ||
        (ClientRandom == NULL_PTR) || (ClientCertLen > DOIP_TLS_CERT_MAX) ||
        ((ClientCert == NULL_PTR) && (ClientCertLen > 0U))) {
        return E_NOT_OK;
    }
    payloadLen = (uint16)(4U + 2U + 16U + 1U + ClientCertLen);
    if (Capacity < (uint16)(5U + payloadLen)) {
        return E_NOT_OK;
    }
    Buffer[0] = 0x16U;
    Buffer[1] = 0x03U;
    Buffer[2] = 0x03U;
    DoIP_WriteBe16(&Buffer[3], payloadLen);
    Buffer[5] = 0x01U;
    Buffer[6] = 0x00U;
    Buffer[7] = 0x00U;
    Buffer[8] = (uint8)(2U + 16U + 1U + ClientCertLen);
    Buffer[9] = 0x03U;
    Buffer[10] = 0x03U;
    for (i = 0U; i < 16U; ++i) {
        Buffer[11U + i] = ClientRandom[i];
    }
    Buffer[27] = ClientCertLen;
    for (i = 0U; i < ClientCertLen; ++i) {
        Buffer[28U + i] = ClientCert[i];
    }
    *Length = (uint16)(28U + ClientCertLen);
    return E_OK;
}

Std_ReturnType DoIP_TlsBuildClientKeyExchange(uint8 *Buffer, uint16 Capacity,
                                              uint16 *Length,
                                              const uint8 *ClientRandom,
                                              const uint8 *ServerRandom,
                                              const uint8 *Psk,
                                              uint8 PskLen)
{
    uint8 confirm[32];
    uint16 i;

    if ((Buffer == NULL_PTR) || (Length == NULL_PTR) ||
        (ClientRandom == NULL_PTR) || (ServerRandom == NULL_PTR) ||
        (Psk == NULL_PTR) || (PskLen < 16U) || (PskLen > DOIP_TLS_PSK_MAX) ||
        (Capacity < 41U)) {
        return E_NOT_OK;
    }
    DoIP_TlsEnsureCrypto();
    DoIP_TlsComputeConfirm(Psk, PskLen, ClientRandom, ServerRandom, confirm);
    Buffer[0] = 0x16U;
    Buffer[1] = 0x03U;
    Buffer[2] = 0x03U;
    DoIP_WriteBe16(&Buffer[3], 36U);
    Buffer[5] = 0x10U;
    Buffer[6] = 0x00U;
    Buffer[7] = 0x00U;
    Buffer[8] = 32U;
    for (i = 0U; i < 32U; ++i) {
        Buffer[9U + i] = confirm[i];
    }
    *Length = 41U;
    return E_OK;
}

Std_ReturnType DoIP_TlsBuildApplicationRecord(uint8 Connection,
                                              uint32 Sequence,
                                              const uint8 *Plain,
                                              uint16 PlainLen,
                                              uint8 *Record,
                                              uint16 Capacity,
                                              uint16 *RecordLen)
{
    if ((Connection >= DOIP_NUM_CONNECTIONS) || (Plain == NULL_PTR) ||
        (Record == NULL_PTR) || (RecordLen == NULL_PTR)) {
        return E_NOT_OK;
    }
    return DoIP_TlsBuildAppRecordWithKey(
        DoIP_Connections[Connection].TlsSessionKey, Sequence, Plain, PlainLen,
        Record, Capacity, RecordLen);
}

Std_ReturnType DoIP_TlsGetLastHandshake(uint8 *Buffer, uint16 Capacity,
                                        uint16 *Length)
{
    if ((Buffer == NULL_PTR) || (Length == NULL_PTR) ||
        (DoIP_TlsLastHandshakeLength == 0U) ||
        (DoIP_TlsLastHandshakeLength > Capacity)) {
        return E_NOT_OK;
    }
    (void)memcpy(Buffer, DoIP_TlsLastHandshake,
                 (size_t)DoIP_TlsLastHandshakeLength);
    *Length = DoIP_TlsLastHandshakeLength;
    return E_OK;
}

Std_ReturnType DoIP_TlsGetLastTxRecord(uint8 *Buffer, uint16 Capacity,
                                       uint16 *Length)
{
    if ((Buffer == NULL_PTR) || (Length == NULL_PTR) ||
        (DoIP_TlsLastTxRecordLength == 0U) ||
        (DoIP_TlsLastTxRecordLength > Capacity)) {
        return E_NOT_OK;
    }
    (void)memcpy(Buffer, DoIP_TlsLastTxRecord,
                 (size_t)DoIP_TlsLastTxRecordLength);
    *Length = DoIP_TlsLastTxRecordLength;
    return E_OK;
}

Std_ReturnType DoIP_SendVehicleAnnouncement(void)
{
    if (DoIP_Initialized == FALSE) {
        return E_NOT_OK;
    }
    DoIP_BuildVehicleIdentification(DoIP_PayloadBuffer);
    return DoIP_SendFrameOn((uint8)DOIP_UDP_PDU_ID, TRUE,
                            DOIP_PT_VEHICLE_ANNOUNCEMENT, DoIP_PayloadBuffer,
                            32U);
}

void DoIP_UdpRxIndication(const uint8 *pData, uint16 len,
                          const TcpIp_SockAddrType *pRemoteAddr)
{
    PduInfoType info;

    (void)pRemoteAddr;
    if (DoIP_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_UNINIT);
        return;
    }
    if (pData == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    info.SduDataPtr = (uint8 *)pData;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = len;
    DoIP_RxIndication(DOIP_UDP_PDU_ID, &info);
}

void DoIP_TcpRxIndication(uint8 SockId, const uint8 *pData, uint16 len)
{
    if (DoIP_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_UNINIT);
        return;
    }
    if (pData == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (SockId >= DOIP_NUM_CONNECTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_ID);
        return;
    }
    if (DoIP_TlsEnabled != FALSE) {
        DoIP_TlsFeedRaw(SockId, pData, len);
    } else {
        DoIP_ProcessStream(SockId, pData, len);
    }
}

void DoIP_TcpConnState(uint8 SockId, boolean Connected)
{
    DoIP_ConnectionType *ctx;

    if (DoIP_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return;
    }
    if (SockId >= DOIP_NUM_CONNECTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return;
    }
    ctx = &DoIP_Connections[SockId];
    if (Connected == TRUE) {
        ctx->State = DOIP_CONNECTION_STATE_ACTIVE;
        ctx->InactivityTimer = 0UL;
        ctx->RxLength = 0U;
        ctx->TlsRxLength = 0U;
        ctx->TlsTxSeq = 0UL;
        ctx->TlsRxSeq = 0UL;
        ctx->TlsEnabled = DoIP_TlsEnabled;
        ctx->TlsState = (DoIP_TlsEnabled != FALSE)
                            ? DOIP_TLS_STATE_WAIT_CLIENT_HELLO
                            : DOIP_TLS_STATE_DISABLED;
    } else {
        DoIP_CloseConnection(ctx);
    }
}

Std_ReturnType DoIP_SendDiagResp(PduIdType TxPduId,
                                 const PduInfoType *PduInfoPtr)
{
    return DoIP_Transmit(TxPduId, PduInfoPtr);
}

Std_ReturnType DoIP_SetPowerMode(uint8 mode)
{
    if (DoIP_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((mode != DOIP_POWER_MODE_NOT_READY) &&
        (mode != DOIP_POWER_MODE_READY)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    DoIP_PowerMode = mode;
    return E_OK;
}

Std_ReturnType DoIP_GetPowerMode(uint8 *mode)
{
    if (DoIP_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (mode == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *mode = DoIP_PowerMode;
    return E_OK;
}

Std_ReturnType DoIP_SetInactivityTimeout(uint32 cycles)
{
    if ((DoIP_Initialized == FALSE) || (cycles == 0UL)) {
        return E_NOT_OK;
    }
    DoIP_InactivityTimeout = cycles;
    return E_OK;
}

Std_ReturnType DoIP_EnableTls(boolean enable)
{
    if (enable == TRUE) {
        boolean available = FALSE;

#if (BSW_CFG_DOIP_TLS_ENABLE == STD_ON) || defined(OSEE_HAS_DOIP_TLS)
        available = TRUE;
#else
        available = DoIP_TlsProfileValid;
#endif
        if (available == FALSE) {
            return E_NOT_OK;
        }
        DoIP_TlsEnabled = TRUE;
        {
            uint8 c;

            for (c = 0U; c < DOIP_NUM_CONNECTIONS; ++c) {
                if (DoIP_Connections[c].State ==
                    DOIP_CONNECTION_STATE_ACTIVE) {
                    DoIP_Connections[c].TlsEnabled = TRUE;
                    DoIP_Connections[c].TlsState =
                        DOIP_TLS_STATE_WAIT_CLIENT_HELLO;
                }
            }
        }
        return E_OK;
    }
    DoIP_TlsEnabled = FALSE;
    {
        uint8 c;

        for (c = 0U; c < DOIP_NUM_CONNECTIONS; ++c) {
            DoIP_Connections[c].TlsEnabled = FALSE;
            DoIP_Connections[c].TlsState = DOIP_TLS_STATE_DISABLED;
        }
    }
    return E_OK;
}

Std_ReturnType DoIP_GetTlsEnabled(boolean *enabled)
{
    if (enabled == NULL_PTR) {
        return E_NOT_OK;
    }
    *enabled = DoIP_TlsEnabled;
    return E_OK;
}

Std_ReturnType DoIP_GetStatistics(DoIP_StatisticsType *stats)
{
    if (stats == NULL_PTR) {
        return E_NOT_OK;
    }
    *stats = DoIP_Statistics;
    return E_OK;
}

Std_ReturnType DoIP_GetVehicleAnnouncement(uint8 *vin, uint16 *logicalAddress)
{
    if ((vin == NULL_PTR) || (logicalAddress == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    (void)BswVin_Get(vin);
    *logicalAddress = DOIP_LOGICAL_ADDRESS_ENTITY;
    return E_OK;
}

Std_ReturnType DoIP_GetConnectionState(uint8 connection,
                                       DoIP_ConnectionStateType *state)
{
    if (connection >= DOIP_NUM_CONNECTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (state == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *state = DoIP_Connections[connection].State;
    return E_OK;
}

void DoIP_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_DOIP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
