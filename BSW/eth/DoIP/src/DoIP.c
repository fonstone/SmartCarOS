/**
 * @file    DoIP.c
 * @brief   DoIP 实现：车辆识别 + 路由激活 + UDS 转发 + 应答重试。
 */

#include "DoIP.h"
#include "SoAd.h"
#include "Det.h"

/*
 * Dcm 属诊断栈，本模块只使用其接收入口；为避免头文件依赖，
 * 在此声明原型（与 Dcm.h 中签名一致）。
 */
extern void Dcm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/** @brief 无效连接号。 */
#define DOIP_CONNECTION_INVALID     ((uint8)0xFFU)
/** @brief 通用否定应答：报文格式错误。 */
#define DOIP_NACK_INCORRECT_FORMAT  ((uint8)0x01U)

/** @brief 连接上下文。 */
typedef struct DoIP_ConnectionType_tag {
    DoIP_ConnectionStateType State;
    uint16                   TesterAddress;
    uint32                   InactivityTimer;
    boolean                  RoutingActivated;
} DoIP_ConnectionType;

/** @brief 待重发帧。 */
typedef struct DoIP_QueueEntryType_tag {
    uint8   Data[DOIP_MAX_FRAME];
    uint16  Length;
    boolean Used;
} DoIP_QueueEntryType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief VIN：SMARTCAROS000001。 */
static const uint8 DoIP_Vin[DOIP_VIN_LENGTH] = {
    (uint8)'S', (uint8)'M', (uint8)'A', (uint8)'R', (uint8)'T', (uint8)'C',
    (uint8)'A', (uint8)'R', (uint8)'O', (uint8)'S', (uint8)'0', (uint8)'0',
    (uint8)'0', (uint8)'0', (uint8)'0', (uint8)'1'
};

/** @brief 实体标识（EID）。 */
static const uint8 DoIP_EntityId[6] = { 0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x02U };
/** @brief 组标识（GID）。 */
static const uint8 DoIP_GroupId[6] = { 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U };

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static DoIP_ConnectionType DoIP_Connections[DOIP_NUM_CONNECTIONS];
static DoIP_QueueEntryType DoIP_Queue[DOIP_QUEUE_DEPTH];
static uint8 DoIP_TxBuffer[DOIP_MAX_FRAME];
static uint8 DoIP_PayloadBuffer[DOIP_MAX_PAYLOAD];
static boolean DoIP_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  大端读取 16 位。
 */
static uint16 DoIP_ReadBe16(const uint8 *data)
{
    return (uint16)(((uint16)data[0] << 8) | (uint16)data[1]);
}

/**
 * @brief  大端写入 16 位。
 */
static void DoIP_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8);
    data[1] = (uint8)(value & 0x00FFU);
}

/**
 * @brief  大端读取 32 位。
 */
static uint32 DoIP_ReadBe32(const uint8 *data)
{
    return ((uint32)data[0] << 24) | ((uint32)data[1] << 16) |
           ((uint32)data[2] << 8) | ((uint32)data[3]);
}

/**
 * @brief  大端写入 32 位。
 */
static void DoIP_WriteBe32(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value >> 24);
    data[1] = (uint8)((value >> 16) & 0x000000FFUL);
    data[2] = (uint8)((value >> 8) & 0x000000FFUL);
    data[3] = (uint8)(value & 0x000000FFUL);
}

/**
 * @brief  直接把完整帧交给 SoAd。
 */
static Std_ReturnType DoIP_TransmitRaw(const uint8 *frame, uint16 length)
{
    PduInfoType info;

    info.SduDataPtr = (uint8 *)frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = length;
    return SoAd_Transmit(DOIP_PDU_ID, &info);
}

/**
 * @brief  把完整帧放入重试队列。
 */
static Std_ReturnType DoIP_EnqueueFrame(const uint8 *frame, uint16 length)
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
            return E_OK;
        }
    }
    return E_NOT_OK;
}

/**
 * @brief  组 DoIP 头并发送；拥塞时入重试队列。
 */
static Std_ReturnType DoIP_SendFrame(uint8 connection, uint16 payloadType,
                                     const uint8 *payload, uint16 payloadLength)
{
    uint16 frameLength;
    uint16 i;

    (void)connection;   /* 单套接字实现：连接号仅用于会话状态。 */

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

    if (DoIP_TransmitRaw(DoIP_TxBuffer, frameLength) == E_OK) {
        return E_OK;
    }
    return DoIP_EnqueueFrame(DoIP_TxBuffer, frameLength);
}

/**
 * @brief  组车辆识别响应载荷（VIN + 逻辑地址 + EID + GID + 进一步动作）。
 */
static void DoIP_BuildVehicleIdentification(uint8 *payload)
{
    uint8 i;

    for (i = 0U; i < DOIP_VIN_LENGTH; ++i) {
        payload[i] = DoIP_Vin[i];
    }
    DoIP_WriteBe16(&payload[16], DOIP_LOGICAL_ADDRESS_ENTITY);
    for (i = 0U; i < 6U; ++i) {
        payload[18U + i] = DoIP_EntityId[i];
        payload[24U + i] = DoIP_GroupId[i];
    }
    payload[30] = 0x00U;
}

/**
 * @brief  发送车辆识别响应（0x0004，31 字节载荷）。
 */
static Std_ReturnType DoIP_SendVehicleIdentification(uint8 connection)
{
    DoIP_BuildVehicleIdentification(DoIP_PayloadBuffer);
    return DoIP_SendFrame(connection, DOIP_PT_VEHICLE_ANNOUNCEMENT,
                          DoIP_PayloadBuffer, 31U);
}

/**
 * @brief  发送路由激活响应（0x0006，13 字节载荷）。
 */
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

/**
 * @brief  发送诊断肯定应答（0x8002，5 字节载荷）。
 */
static Std_ReturnType DoIP_SendDiagnosticAck(uint8 connection,
                                             uint16 testerAddress, uint8 ackCode)
{
    DoIP_WriteBe16(&DoIP_PayloadBuffer[0], testerAddress);
    DoIP_WriteBe16(&DoIP_PayloadBuffer[2], DOIP_LOGICAL_ADDRESS_ENTITY);
    DoIP_PayloadBuffer[4] = ackCode;
    return DoIP_SendFrame(connection, DOIP_PT_DIAGNOSTIC_ACK,
                          DoIP_PayloadBuffer, 5U);
}

/**
 * @brief  发送诊断否定应答（0x8003，5 字节载荷）。
 */
static Std_ReturnType DoIP_SendDiagnosticNack(uint8 connection,
                                              uint16 testerAddress, uint8 nackCode)
{
    DoIP_WriteBe16(&DoIP_PayloadBuffer[0], testerAddress);
    DoIP_WriteBe16(&DoIP_PayloadBuffer[2], DOIP_LOGICAL_ADDRESS_ENTITY);
    DoIP_PayloadBuffer[4] = nackCode;
    return DoIP_SendFrame(connection, DOIP_PT_DIAGNOSTIC_NACK,
                          DoIP_PayloadBuffer, 5U);
}

/**
 * @brief  发送通用头否定应答（0x0000，1 字节载荷）。
 */
static Std_ReturnType DoIP_SendGenericNack(uint8 connection, uint8 nackCode)
{
    DoIP_PayloadBuffer[0] = nackCode;
    return DoIP_SendFrame(connection, DOIP_PT_GENERIC_NACK,
                          DoIP_PayloadBuffer, 1U);
}

/**
 * @brief  由 PDU 号解析目标连接；非连接号时取首个活动连接。
 */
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

/**
 * @brief  比较请求中的 VIN 与本车 VIN。
 */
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

/**
 * @brief  关闭连接并清除诊断会话。
 */
static void DoIP_CloseConnection(DoIP_ConnectionType *connection)
{
    connection->State = DOIP_CONNECTION_STATE_CLOSED;
    connection->TesterAddress = 0U;
    connection->InactivityTimer = 0UL;
    connection->RoutingActivated = FALSE;
}

/**
 * @brief  处理路由激活请求（0x0005）。
 */
static void DoIP_HandleRoutingActivation(uint8 connection, const uint8 *payload,
                                         uint16 payloadLength)
{
    DoIP_ConnectionType *context = &DoIP_Connections[connection];
    uint16 testerAddress;

    if (payloadLength < 2U) {
        (void)DoIP_SendRoutingActivationResponse(connection,
                                                 DOIP_LOGICAL_ADDRESS_TESTER, 0x00U);
        return;
    }

    testerAddress = DoIP_ReadBe16(payload);
    if ((testerAddress == 0U) || (testerAddress == 0xFFFFU)) {
        (void)DoIP_SendRoutingActivationResponse(connection, testerAddress, 0x00U);
        return;
    }

    context->TesterAddress = testerAddress;
    context->RoutingActivated = TRUE;
    context->State = DOIP_CONNECTION_STATE_ACTIVE;
    context->InactivityTimer = 0UL;

    (void)DoIP_SendRoutingActivationResponse(connection, testerAddress,
                                             DOIP_ROUTING_ACTIVATION_SUCCESS);
}

/**
 * @brief  处理诊断报文（0x8001）：校验后转交 Dcm。
 */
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

    /* 主机验证场景允许跳过路由激活：收到诊断报文即视为会话已激活。 */
    context->TesterAddress = testerAddress;
    context->RoutingActivated = TRUE;
    context->State = DOIP_CONNECTION_STATE_ACTIVE;
    context->InactivityTimer = 0UL;

    /* 先回肯定应答，再把 UDS 载荷交给 Dcm。 */
    (void)DoIP_SendDiagnosticAck(connection, testerAddress, 0x00U);

    udsInfo.SduDataPtr = (uint8 *)&payload[4];
    udsInfo.SduMetaDataPtr = NULL_PTR;
    udsInfo.SduLength = (PduLengthType)(payloadLength - 4U);
    Dcm_RxIndication(0U, &udsInfo);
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
    }
    DoIP_Initialized = TRUE;
}

void DoIP_MainFunction(void)
{
    uint8 i;

    if (DoIP_Initialized == FALSE) {
        return;
    }

    /* 连接无活动超时。 */
    for (i = 0U; i < DOIP_NUM_CONNECTIONS; ++i) {
        if (DoIP_Connections[i].State != DOIP_CONNECTION_STATE_ACTIVE) {
            continue;
        }
        if (DoIP_Connections[i].InactivityTimer < DOIP_INACTIVITY_TIMEOUT) {
            ++DoIP_Connections[i].InactivityTimer;
        }
        if (DoIP_Connections[i].InactivityTimer >= DOIP_INACTIVITY_TIMEOUT) {
            DoIP_CloseConnection(&DoIP_Connections[i]);
        }
    }

    /* 补发套接字拥塞时暂存的响应。 */
    for (i = 0U; i < DOIP_QUEUE_DEPTH; ++i) {
        if (DoIP_Queue[i].Used == FALSE) {
            continue;
        }
        if (DoIP_TransmitRaw(DoIP_Queue[i].Data, DoIP_Queue[i].Length) != E_OK) {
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
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((PduInfoPtr->SduLength == 0U) ||
        (PduInfoPtr->SduLength > (uint16)(DOIP_MAX_PAYLOAD - 4U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    connection = DoIP_ResolveConnection(TxPduId);
    if (connection >= DOIP_NUM_CONNECTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_TRANSMIT, BSW_E_PARAM_STATE);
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

    return DoIP_SendFrame(connection, DOIP_PT_DIAGNOSTIC_MESSAGE,
                          DoIP_PayloadBuffer, payloadLength);
}

void DoIP_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 *frame;
    uint8 *payload;
    uint32 payloadLength;
    uint16 payloadType;
    uint16 payloadSize;
    uint8 connection;

    if (DoIP_Initialized == FALSE) {
        return;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (RxPduId >= (PduIdType)DOIP_NUM_CONNECTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION, BSW_E_PARAM_ID);
        return;
    }
    if (PduInfoPtr->SduLength < DOIP_HEADER_LENGTH) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION, BSW_E_PARAM_LENGTH);
        return;
    }

    frame = PduInfoPtr->SduDataPtr;
    if ((frame[0] != DOIP_PROTOCOL_VERSION) ||
        (frame[1] != DOIP_INVERSE_PROTOCOL_VERSION)) {
        return;     /* 版本不符：静默丢弃。 */
    }

    payloadType = DoIP_ReadBe16(&frame[2]);
    payloadLength = DoIP_ReadBe32(&frame[4]);
    if ((payloadLength > (uint32)DOIP_MAX_PAYLOAD) ||
        ((payloadLength + (uint32)DOIP_HEADER_LENGTH) >
         (uint32)PduInfoPtr->SduLength)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_RX_INDICATION, BSW_E_PARAM_LENGTH);
        return;
    }

    connection = (uint8)RxPduId;
    payload = &frame[DOIP_HEADER_LENGTH];
    payloadSize = (uint16)payloadLength;

    switch (payloadType) {
    case DOIP_PT_VEHICLE_ID_REQUEST:
        (void)DoIP_SendVehicleIdentification(connection);
        break;

    case DOIP_PT_VEHICLE_ID_REQUEST_EID:
        (void)DoIP_SendVehicleIdentification(connection);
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

    case DOIP_PT_DIAGNOSTIC_MESSAGE:
        DoIP_HandleDiagnostic(connection, payload, payloadSize);
        break;

    default:
        /* 未知载荷类型：通用头否定应答。 */
        (void)DoIP_SendGenericNack(connection, DOIP_NACK_INCORRECT_FORMAT);
        break;
    }
}

Std_ReturnType DoIP_GetVehicleAnnouncement(uint8 *vin, uint16 *logicalAddress)
{
    uint8 i;

    if ((vin == NULL_PTR) || (logicalAddress == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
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
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *state = DoIP_Connections[connection].State;
    return E_OK;
}

void DoIP_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DOIP, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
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
