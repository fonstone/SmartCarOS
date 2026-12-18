/**
 * @file    DoIP.c
 * @brief   DoIP 实现：车辆发现/路由激活/诊断透传/活动检测/状态与电源模式/重试。
 */

#include "DoIP.h"
#include "SoAd.h"
#include "TcpIp.h"
#include "Det.h"

extern void Dcm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

#define DOIP_CONNECTION_INVALID     ((uint8)0xFFU)
#define DOIP_NACK_INCORRECT_FORMAT  ((uint8)0x01U)

typedef struct DoIP_ConnectionType_tag {
    DoIP_ConnectionStateType State;
    uint16                   TesterAddress;
    uint32                   InactivityTimer;
    boolean                  RoutingActivated;
} DoIP_ConnectionType;

typedef struct DoIP_QueueEntryType_tag {
    uint8   Data[DOIP_MAX_FRAME];
    uint16  Length;
    boolean Used;
} DoIP_QueueEntryType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief VIN：SMARTCAROS0000001（17 字节）。 */
static const uint8 DoIP_Vin[DOIP_VIN_LENGTH] = {
    (uint8)'S', (uint8)'M', (uint8)'A', (uint8)'R', (uint8)'T', (uint8)'C',
    (uint8)'A', (uint8)'R', (uint8)'O', (uint8)'S', (uint8)'V', (uint8)'I',
    (uint8)'N', (uint8)'0', (uint8)'0', (uint8)'0', (uint8)'1'
};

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
static uint8 DoIP_TxBuffer[DOIP_MAX_FRAME];
static uint8 DoIP_PayloadBuffer[DOIP_MAX_PAYLOAD];
static DoIP_StatisticsType DoIP_Statistics;
static uint32 DoIP_InactivityTimeout;
static boolean DoIP_TlsEnabled;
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

    if (length > DOIP_MAX_FRAME) {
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

static Std_ReturnType DoIP_SendFrameOn(uint8 pduId, boolean isUdp,
                                       uint16 payloadType,
                                       const uint8 *payload,
                                       uint16 payloadLength)
{
    uint16 frameLength;
    uint16 i;
    Std_ReturnType ret;

    if (payloadLength > DOIP_MAX_PAYLOAD) {
        return E_NOT_OK;
    }
    DoIP_TxBuffer[0] = DOIP_PROTOCOL_VERSION;
    DoIP_TxBuffer[1] = DOIP_INVERSE_PROTOCOL_VERSION;
    DoIP_WriteBe16(&DoIP_TxBuffer[2], payloadType);
    DoIP_WriteBe32(&DoIP_TxBuffer[4], (uint32)payloadLength);
    for (i = 0U; i < payloadLength; ++i) {
        DoIP_TxBuffer[DOIP_HEADER_LENGTH + i] = payload[i];
    }
    frameLength = (uint16)(DOIP_HEADER_LENGTH + payloadLength);

    ret = DoIP_TransmitRawPdu(pduId, DoIP_TxBuffer, frameLength, isUdp);
    if (ret != E_OK) {
        ret = DoIP_EnqueueFrame(DoIP_TxBuffer, frameLength, pduId, isUdp);
    }
    if (ret == E_OK) {
        ++DoIP_Statistics.TxFrames;
    }
    return ret;
}

static Std_ReturnType DoIP_SendFrame(uint8 connection, uint16 payloadType,
                                     const uint8 *payload, uint16 payloadLength)
{
    (void)connection;
    if (DoIP_LastRxPdu == DOIP_UDP_PDU_ID) {
        return DoIP_SendFrameOn((uint8)DOIP_UDP_PDU_ID, TRUE, payloadType,
                                payload, payloadLength);
    }
    return DoIP_SendFrameOn((uint8)DOIP_PDU_ID, FALSE, payloadType, payload,
                            payloadLength);
}

static void DoIP_BuildVehicleIdentification(uint8 *payload)
{
    uint8 i;

    for (i = 0U; i < DOIP_VIN_LENGTH; ++i) {
        payload[i] = DoIP_Vin[i];
    }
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
    uint8 i;

    for (i = 0U; i < DOIP_VIN_LENGTH; ++i) {
        if (vin[i] != DoIP_Vin[i]) {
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
    DoIP_InactivityTimeout = DOIP_INACTIVITY_TIMEOUT;
    DoIP_TlsEnabled = FALSE;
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
    return DoIP_SendFrameOn((uint8)DOIP_PDU_ID, FALSE,
                            DOIP_PT_DIAGNOSTIC_MESSAGE, DoIP_PayloadBuffer,
                            payloadLength);
}

void DoIP_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 *frame;
    uint8 *payload;
    uint32 payloadLength;
    uint16 payloadType;
    uint16 payloadSize;
    uint8 connection;
    boolean isUdp = FALSE;
    uint16 i;

    if (DoIP_Initialized == FALSE) {
        return;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (RxPduId == DOIP_UDP_PDU_ID) {
        isUdp = TRUE;
        connection = 0U;
        DoIP_LastRxPdu = DOIP_UDP_PDU_ID;
    } else {
        if (RxPduId >= (PduIdType)DOIP_NUM_CONNECTIONS) {
            BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                           BSW_E_PARAM_ID);
            return;
        }
        connection = (uint8)RxPduId;
        DoIP_LastRxPdu = DOIP_PDU_ID;
    }
    if (PduInfoPtr->SduLength < DOIP_HEADER_LENGTH) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_LENGTH);
        return;
    }

    frame = PduInfoPtr->SduDataPtr;
    if ((frame[0] != DOIP_PROTOCOL_VERSION) ||
        (frame[1] != DOIP_INVERSE_PROTOCOL_VERSION)) {
        return;
    }
    payloadType = DoIP_ReadBe16(&frame[2]);
    payloadLength = DoIP_ReadBe32(&frame[4]);
    if ((payloadLength > (uint32)DOIP_MAX_PAYLOAD) ||
        ((payloadLength + (uint32)DOIP_HEADER_LENGTH) >
         (uint32)PduInfoPtr->SduLength)) {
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
    PduInfoType info;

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
    DoIP_RxIndication((PduIdType)SockId, &info);
}

void DoIP_TcpConnState(uint8 SockId, boolean Connected)
{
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
    if (Connected == TRUE) {
        DoIP_Connections[SockId].State = DOIP_CONNECTION_STATE_ACTIVE;
        DoIP_Connections[SockId].InactivityTimer = 0UL;
    } else {
        DoIP_CloseConnection(&DoIP_Connections[SockId]);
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
#if (BSW_CFG_DOIP_TLS_ENABLE == STD_ON) || defined(OSEE_HAS_DOIP_TLS)
        DoIP_TlsEnabled = TRUE;
        return E_OK;
#else
        return E_NOT_OK;
#endif
    }
    DoIP_TlsEnabled = FALSE;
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
    uint8 i;

    if ((vin == NULL_PTR) || (logicalAddress == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    for (i = 0U; i < DOIP_VIN_LENGTH; ++i) {
        vin[i] = DoIP_Vin[i];
    }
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
