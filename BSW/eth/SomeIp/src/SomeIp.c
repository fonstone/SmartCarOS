/**
 * @file    SomeIp.c
 * @brief   SomeIp 实现：RPC/事件/序列化/服务发现（SOME/IP-SD）。
 */

#include "SomeIp.h"
#include "SoAd.h"
#include "Det.h"

#define SOMEIP_REQUEST_TIMEOUT_CYCLES   ((uint16)100U)

#define SOMEIP_SD_ENTRY_SIZE            ((uint16)16U)
#define SOMEIP_SD_OPTION_LEN            ((uint16)12U)
#define SOMEIP_SD_ENTRY_FIND            ((uint8)0x00U)
#define SOMEIP_SD_ENTRY_OFFER           ((uint8)0x01U)
#define SOMEIP_SD_ENTRY_SUBSCRIBE       ((uint8)0x06U)
#define SOMEIP_SD_ENTRY_SUBSCRIBE_ACK   ((uint8)0x07U)
#define SOMEIP_SD_ENTRY_SUBSCRIBE_NACK  ((uint8)0x08U)
#define SOMEIP_SD_OPTION_IPV4_ENDPOINT  ((uint8)0x04U)

typedef struct SomeIp_ServiceRuntimeType_tag {
    SomeIp_ServiceInstanceType Info;
    PduIdType   TxPduId;
    boolean     Valid;
    boolean     Offered;
    uint16      OfferTimer;
    uint32      Ttl;
} SomeIp_ServiceRuntimeType;

typedef struct SomeIp_MethodRuntimeType_tag {
    boolean   Valid;
    uint16    ServiceId;
    uint16    MethodId;
    uint8     MsgType;
    PduIdType TxPduId;
} SomeIp_MethodRuntimeType;

typedef struct SomeIp_RemoteServiceType_tag {
    boolean Valid;
    boolean Available;
    uint16  ServiceId;
    uint16  InstanceId;
    uint8   MajorVersion;
    uint8   MinorVersion;
    uint32  Ttl;
    uint32  IpAddr;
    uint16  Port;
    uint8   Protocol;
    uint32  AgeCycles;
} SomeIp_RemoteServiceType;

typedef struct SomeIp_PendingType_tag {
    boolean Active;
    uint16  ServiceId;
    uint16  MethodId;
    uint16  ClientId;
    uint16  SessionId;
    uint16  Timer;
} SomeIp_PendingType;

typedef struct SomeIp_MethodHandlerEntryType_tag {
    boolean Valid;
    uint16  ServiceId;
    uint16  MethodId;
    SomeIp_MethodHandlerType Handler;
} SomeIp_MethodHandlerEntryType;

typedef struct SomeIp_ResponseHandlerEntryType_tag {
    boolean Valid;
    uint16  ServiceId;
    uint16  MethodId;
    SomeIp_ResponseHandlerType Handler;
} SomeIp_ResponseHandlerEntryType;

typedef struct SomeIp_EventHandlerEntryType_tag {
    boolean Valid;
    uint16  ServiceId;
    uint16  EventId;
    SomeIp_NotifyHandlerType Handler;
} SomeIp_EventHandlerEntryType;

typedef struct SomeIp_TpSlotType_tag {
    boolean Active;
    uint16  ServiceId;
    uint16  MethodId;
    uint16  ClientId;
    uint16  SessionId;
    uint8   MessageType;
    uint8   InterfaceVersion;
    uint8   ReturnCode;
    uint16  Received;
    uint16  Timer;
    uint8   Buffer[SOMEIP_TP_MAX_MESSAGE];
} SomeIp_TpSlotType;

typedef struct SomeIp_SubscriptionType_tag {
    boolean Active;
    uint16  ServiceId;
    uint16  InstanceId;
    uint16  EventgroupId;
    uint16  PeerServiceId;
} SomeIp_SubscriptionType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const SomeIp_ServiceInstanceType SomeIp_DefaultServices[] = {
    { 0x1234U, 1U, 1U, 0U, TRUE },
    { 0x1235U, 1U, 1U, 0U, FALSE },
    { 0x4321U, 1U, 1U, 0U, TRUE }
};

static const SomeIp_SdConfigType SomeIp_DefaultSdConfig = {
    SOMEIP_SD_MULTICAST_ADDR,
    SOMEIP_SD_PORT,
    1000U,
    3UL
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static SomeIp_ServiceRuntimeType SomeIp_Services[SOMEIP_MAX_SERVICES];
static SomeIp_MethodRuntimeType SomeIp_Methods[SOMEIP_MAX_METHODS];
static SomeIp_RemoteServiceType SomeIp_RemoteServices[SOMEIP_MAX_REMOTE_SERVICES];
static SomeIp_PendingType SomeIp_Pending[SOMEIP_MAX_PENDING];
static SomeIp_MethodHandlerEntryType
    SomeIp_MethodHandlers[SOMEIP_MAX_METHODS];
static SomeIp_ResponseHandlerEntryType
    SomeIp_ResponseHandlers[SOMEIP_MAX_METHODS];
static SomeIp_EventHandlerEntryType SomeIp_EventHandlers[SOMEIP_MAX_EVENTS];
static SomeIp_SubscriptionType SomeIp_Subscriptions[SOMEIP_MAX_EVENTS];
static SomeIp_TpSlotType SomeIp_TpSlots[SOMEIP_TP_SLOTS];
static uint8 SomeIp_TpRxBuffer[SOMEIP_HEADER_LENGTH + SOMEIP_TP_MAX_MESSAGE];
static SomeIp_SdConfigType SomeIp_SdConfig;
static SomeIp_StatisticsType SomeIp_Statistics;
static uint8 SomeIp_TxBuffer[SOMEIP_MAX_FRAME];
static uint8 SomeIp_ResponseBuffer[SOMEIP_MAX_PAYLOAD];
static uint8 SomeIp_SdTxBuffer[SOMEIP_MAX_FRAME];
static uint8 SomeIp_Queue[SOMEIP_QUEUE_DEPTH][SOMEIP_MAX_FRAME];
static uint16 SomeIp_QueueLength[SOMEIP_QUEUE_DEPTH];
static uint8 SomeIp_QueuePduId[SOMEIP_QUEUE_DEPTH];
static uint8 SomeIp_QueueHead;
static uint8 SomeIp_QueueTail;
static uint8 SomeIp_QueueCount;
static uint16 SomeIp_SessionId;
static boolean SomeIp_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static PduIdType SomeIp_TxPduOf(uint16 serviceId, uint16 methodId);
static uint8 SomeIp_InterfaceVersionOf(uint16 serviceId);

static void SomeIp_SoAdRxHandler(PduIdType RxPduId,
                                 const PduInfoType *PduInfoPtr)
{
    (void)SomeIp_RxIndication(RxPduId, PduInfoPtr);
}

/*==============================================================================
 * 字节序与序列化辅助
 *============================================================================*/
static uint16 SomeIp_ReadBe16(const uint8 *data)
{
    return (uint16)(((uint16)data[0] << 8U) | (uint16)data[1]);
}

static uint32 SomeIp_ReadBe32(const uint8 *data)
{
    return ((uint32)data[0] << 24U) | ((uint32)data[1] << 16U) |
           ((uint32)data[2] << 8U) | (uint32)data[3];
}

static void SomeIp_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8U);
    data[1] = (uint8)(value & 0xFFU);
}

static void SomeIp_WriteBe32(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value >> 24U);
    data[1] = (uint8)((value >> 16U) & 0xFFU);
    data[2] = (uint8)((value >> 8U) & 0xFFU);
    data[3] = (uint8)(value & 0xFFU);
}

static uint32 SomeIp_ReadBe24(const uint8 *data)
{
    return ((uint32)data[0] << 16U) | ((uint32)data[1] << 8U) |
           (uint32)data[2];
}

static void SomeIp_WriteBe24(uint8 *data, uint32 value)
{
    data[0] = (uint8)((value >> 16U) & 0xFFU);
    data[1] = (uint8)((value >> 8U) & 0xFFU);
    data[2] = (uint8)(value & 0xFFU);
}

void SomeIp_SerializeUint8(uint8 *buffer, uint8 value)
{
    if (buffer != NULL_PTR) {
        buffer[0] = value;
    }
}

void SomeIp_SerializeUint16(uint8 *buffer, uint16 value)
{
    if (buffer != NULL_PTR) {
        SomeIp_WriteBe16(buffer, value);
    }
}

void SomeIp_SerializeUint32(uint8 *buffer, uint32 value)
{
    if (buffer != NULL_PTR) {
        SomeIp_WriteBe32(buffer, value);
    }
}

void SomeIp_SerializeUint64(uint8 *buffer, uint64 value)
{
    uint8 i;

    if (buffer == NULL_PTR) {
        return;
    }
    for (i = 0U; i < 8U; ++i) {
        buffer[7U - i] = (uint8)(value & 0xFFU);
        value >>= 8U;
    }
}

uint8 SomeIp_DeserializeUint8(const uint8 *buffer)
{
    return (buffer == NULL_PTR) ? 0U : buffer[0];
}

uint16 SomeIp_DeserializeUint16(const uint8 *buffer)
{
    return (buffer == NULL_PTR) ? 0U : SomeIp_ReadBe16(buffer);
}

uint32 SomeIp_DeserializeUint32(const uint8 *buffer)
{
    return (buffer == NULL_PTR) ? 0UL : SomeIp_ReadBe32(buffer);
}

uint64 SomeIp_DeserializeUint64(const uint8 *buffer)
{
    uint64 value = 0UL;
    uint8 i;

    if (buffer == NULL_PTR) {
        return 0UL;
    }
    for (i = 0U; i < 8U; ++i) {
        value = (value << 8U) | (uint64)buffer[i];
    }
    return value;
}

Std_ReturnType SomeIp_SerializeString(uint8 *buffer, uint16 capacity,
                                      const char *text, uint16 *written)
{
    uint16 len = 0U;
    uint16 i;

    if ((buffer == NULL_PTR) || (text == NULL_PTR) ||
        (written == NULL_PTR) || (capacity == 0U)) {
        return E_NOT_OK;
    }
    while ((len < capacity) && (text[len] != '\0')) {
        ++len;
    }
    if ((len >= capacity) || (text[len] != '\0')) {
        return E_NOT_OK;
    }
    for (i = 0U; i < len; ++i) {
        buffer[i] = (uint8)text[i];
    }
    buffer[len] = 0U;
    *written = (uint16)(len + 1U);
    return E_OK;
}

Std_ReturnType SomeIp_DeserializeString(const uint8 *buffer, uint16 length,
                                        char *text, uint16 capacity,
                                        uint16 *written)
{
    uint16 len = 0U;

    if ((buffer == NULL_PTR) || (text == NULL_PTR) || (written == NULL_PTR) ||
        (capacity == 0U)) {
        return E_NOT_OK;
    }
    while ((len < length) && (buffer[len] != 0U) && (len < capacity)) {
        text[len] = (char)buffer[len];
        ++len;
    }
    if ((len >= capacity) || (len >= length)) {
        if (len < capacity) {
            text[len] = '\0';
        }
        return E_NOT_OK;
    }
    text[len] = '\0';
    *written = (uint16)(len + 1U);
    return E_OK;
}

/*==============================================================================
 * 队列与报文发送
 *============================================================================*/
static uint16 SomeIp_NextSessionId(void)
{
    ++SomeIp_SessionId;
    if (SomeIp_SessionId == 0U) {
        SomeIp_SessionId = 1U;
    }
    return SomeIp_SessionId;
}

static Std_ReturnType SomeIp_Enqueue(const uint8 *frame, uint16 length,
                                     uint8 pduId)
{
    uint8 *slot;
    uint16 i;

    if ((SomeIp_QueueCount >= SOMEIP_QUEUE_DEPTH) ||
        (length > SOMEIP_MAX_FRAME)) {
        return E_NOT_OK;
    }
    slot = SomeIp_Queue[SomeIp_QueueHead];
    for (i = 0U; i < length; ++i) {
        slot[i] = frame[i];
    }
    SomeIp_QueueLength[SomeIp_QueueHead] = length;
    SomeIp_QueuePduId[SomeIp_QueueHead] = pduId;
    SomeIp_QueueHead =
        (uint8)((SomeIp_QueueHead + 1U) % SOMEIP_QUEUE_DEPTH);
    ++SomeIp_QueueCount;
    return E_OK;
}

static Std_ReturnType SomeIp_TransmitFrame(uint8 pduId, const uint8 *frame,
                                           uint16 length)
{
    PduInfoType info;

    info.SduDataPtr = (uint8 *)frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = length;
    return SoAd_Transmit((PduIdType)pduId, &info);
}

static Std_ReturnType SomeIp_TransmitOrQueue(uint8 pduId, const uint8 *frame,
                                             uint16 length)
{
    if (SomeIp_TransmitFrame(pduId, frame, length) == E_OK) {
        return E_OK;
    }
    return SomeIp_Enqueue(frame, length, pduId);
}

static void SomeIp_DecodeHeader(const uint8 *frame, SomeIp_MessageHeaderType *hdr)
{
    hdr->serviceId = SomeIp_ReadBe16(&frame[0]);
    hdr->methodId = SomeIp_ReadBe16(&frame[2]);
    hdr->length = SomeIp_ReadBe32(&frame[4]);
    hdr->clientId = SomeIp_ReadBe16(&frame[8]);
    hdr->sessionId = SomeIp_ReadBe16(&frame[10]);
    hdr->protocolVersion = frame[12];
    hdr->interfaceVersion = frame[13];
    hdr->messageType = frame[14];
    hdr->returnCode = frame[15];
}

static void SomeIp_EncodeHeader(uint8 *frame, const SomeIp_MessageHeaderType *hdr)
{
    SomeIp_WriteBe16(&frame[0], hdr->serviceId);
    SomeIp_WriteBe16(&frame[2], hdr->methodId);
    SomeIp_WriteBe32(&frame[4], hdr->length);
    SomeIp_WriteBe16(&frame[8], hdr->clientId);
    SomeIp_WriteBe16(&frame[10], hdr->sessionId);
    frame[12] = hdr->protocolVersion;
    frame[13] = hdr->interfaceVersion;
    frame[14] = hdr->messageType;
    frame[15] = hdr->returnCode;
}

static Std_ReturnType SomeIp_ParseHeader(const uint8 *frame, uint16 len,
                                         SomeIp_MessageHeaderType *hdr,
                                         uint16 *payloadLen)
{
    if (len < SOMEIP_HEADER_LENGTH) {
        return E_NOT_OK;
    }
    SomeIp_DecodeHeader(frame, hdr);
    if ((hdr->length < 8UL) ||
        (hdr->length > ((uint32)len - 8UL))) {
        return E_NOT_OK;
    }
    *payloadLen = (uint16)(hdr->length - 8UL);
    return E_OK;
}

static Std_ReturnType SomeIp_SendFrame(uint16 serviceId, uint16 methodId,
                                       uint8 messageType, uint16 clientId,
                                       uint16 sessionId, uint8 ifaceVersion,
                                       uint8 returnCode, const uint8 *payload,
                                       uint16 payloadLen)
{
    SomeIp_MessageHeaderType hdr;
    uint16 frameLen;
    uint16 i;

    if ((payload == NULL_PTR) && (payloadLen > 0U)) {
        return E_NOT_OK;
    }
    if (payloadLen > SOMEIP_MAX_PAYLOAD) {
        return E_NOT_OK;
    }
    hdr.serviceId = serviceId;
    hdr.methodId = methodId;
    hdr.length = 8UL + (uint32)payloadLen;
    hdr.clientId = clientId;
    hdr.sessionId = sessionId;
    hdr.protocolVersion = SOMEIP_PROTOCOL_VERSION;
    hdr.interfaceVersion = ifaceVersion;
    hdr.messageType = messageType;
    hdr.returnCode = returnCode;
    SomeIp_EncodeHeader(SomeIp_TxBuffer, &hdr);
    for (i = 0U; i < payloadLen; ++i) {
        SomeIp_TxBuffer[SOMEIP_HEADER_LENGTH + i] = payload[i];
    }
    frameLen = (uint16)(SOMEIP_HEADER_LENGTH + payloadLen);
    return SomeIp_TransmitOrQueue((uint8)SomeIp_TxPduOf(serviceId, methodId),
                                  SomeIp_TxBuffer, frameLen);
}

/*==============================================================================
 * 服务/方法/回调表查询
 *============================================================================*/
static SomeIp_ServiceRuntimeType *SomeIp_FindServiceByService(uint16 serviceId)
{
    uint8 i;

    for (i = 0U; i < SOMEIP_MAX_SERVICES; ++i) {
        if ((SomeIp_Services[i].Valid == TRUE) &&
            (SomeIp_Services[i].Info.serviceId == serviceId)) {
            return &SomeIp_Services[i];
        }
    }
    return NULL_PTR;
}

static SomeIp_ServiceRuntimeType *SomeIp_FindService(uint16 serviceId,
                                                     uint16 instanceId)
{
    uint8 i;

    for (i = 0U; i < SOMEIP_MAX_SERVICES; ++i) {
        if ((SomeIp_Services[i].Valid == TRUE) &&
            (SomeIp_Services[i].Info.serviceId == serviceId) &&
            (SomeIp_Services[i].Info.instanceId == instanceId)) {
            return &SomeIp_Services[i];
        }
    }
    return NULL_PTR;
}

static uint8 SomeIp_InterfaceVersionOf(uint16 serviceId)
{
    SomeIp_ServiceRuntimeType *svc = SomeIp_FindServiceByService(serviceId);

    return (svc != NULL_PTR) ? svc->Info.majorVersion
                             : SOMEIP_INTERFACE_VERSION;
}

static PduIdType SomeIp_TxPduOf(uint16 serviceId, uint16 methodId)
{
    uint8 i;
    SomeIp_ServiceRuntimeType *svc;

    for (i = 0U; i < SOMEIP_MAX_METHODS; ++i) {
        if ((SomeIp_Methods[i].Valid == TRUE) &&
            (SomeIp_Methods[i].ServiceId == serviceId) &&
            (SomeIp_Methods[i].MethodId == methodId)) {
            return SomeIp_Methods[i].TxPduId;
        }
    }
    svc = SomeIp_FindServiceByService(serviceId);
    if (svc != NULL_PTR) {
        return svc->TxPduId;
    }
    return SOMEIP_PDU_ID;
}

static SomeIp_MethodHandlerEntryType *SomeIp_FindMethodHandler(uint16 serviceId,
                                                               uint16 methodId)
{
    uint8 i;

    for (i = 0U; i < SOMEIP_MAX_METHODS; ++i) {
        if ((SomeIp_MethodHandlers[i].Valid == TRUE) &&
            (SomeIp_MethodHandlers[i].ServiceId == serviceId) &&
            (SomeIp_MethodHandlers[i].MethodId == methodId)) {
            return &SomeIp_MethodHandlers[i];
        }
    }
    return NULL_PTR;
}

static SomeIp_ResponseHandlerEntryType *SomeIp_FindResponseHandler(
    uint16 serviceId, uint16 methodId)
{
    uint8 i;

    for (i = 0U; i < SOMEIP_MAX_METHODS; ++i) {
        if ((SomeIp_ResponseHandlers[i].Valid == TRUE) &&
            (SomeIp_ResponseHandlers[i].ServiceId == serviceId) &&
            (SomeIp_ResponseHandlers[i].MethodId == methodId)) {
            return &SomeIp_ResponseHandlers[i];
        }
    }
    return NULL_PTR;
}

static SomeIp_EventHandlerEntryType *SomeIp_FindEventHandler(uint16 serviceId,
                                                             uint16 eventId)
{
    uint8 i;

    for (i = 0U; i < SOMEIP_MAX_EVENTS; ++i) {
        if ((SomeIp_EventHandlers[i].Valid == TRUE) &&
            (SomeIp_EventHandlers[i].ServiceId == serviceId) &&
            (SomeIp_EventHandlers[i].EventId == eventId)) {
            return &SomeIp_EventHandlers[i];
        }
    }
    return NULL_PTR;
}

static Std_ReturnType SomeIp_SendError(uint16 serviceId, uint16 methodId,
                                       uint16 clientId, uint16 sessionId,
                                       uint8 ifaceVersion, uint8 returnCode)
{
    Std_ReturnType ret;

    ret = SomeIp_SendFrame(serviceId, methodId, SOMEIP_MSG_ERROR, clientId,
                           sessionId, ifaceVersion, returnCode, NULL_PTR, 0U);
    ++SomeIp_Statistics.ErrorResponses;
    return ret;
}

static SomeIp_PendingType *SomeIp_FindPending(uint16 serviceId,
                                              uint16 methodId,
                                              uint16 clientId,
                                              uint16 sessionId)
{
    uint8 i;

    for (i = 0U; i < SOMEIP_MAX_PENDING; ++i) {
        if ((SomeIp_Pending[i].Active == TRUE) &&
            (SomeIp_Pending[i].ServiceId == serviceId) &&
            (SomeIp_Pending[i].MethodId == methodId) &&
            (SomeIp_Pending[i].ClientId == clientId) &&
            (SomeIp_Pending[i].SessionId == sessionId)) {
            return &SomeIp_Pending[i];
        }
    }
    return NULL_PTR;
}

/*==============================================================================
 * SOME/IP-SD 实现
 *============================================================================*/
static void SomeIpSd_UpdateRemote(uint16 serviceId, uint16 instanceId,
                                  uint8 majorVersion, uint8 minorVersion,
                                  uint32 ttl, uint32 ipAddr, uint16 port,
                                  uint8 protocol)
{
    uint8 i;
    uint8 slot = SOMEIP_MAX_REMOTE_SERVICES;
    SomeIp_RemoteServiceType *entry;

    for (i = 0U; i < SOMEIP_MAX_REMOTE_SERVICES; ++i) {
        if ((SomeIp_RemoteServices[i].Valid == TRUE) &&
            (SomeIp_RemoteServices[i].ServiceId == serviceId) &&
            (SomeIp_RemoteServices[i].InstanceId == instanceId)) {
            slot = i;
            break;
        }
        if (SomeIp_RemoteServices[i].Valid == FALSE) {
            if (slot == SOMEIP_MAX_REMOTE_SERVICES) {
                slot = i;
            }
        }
    }
    if (slot >= SOMEIP_MAX_REMOTE_SERVICES) {
        if (ttl == 0UL) {
            return;
        }
        slot = 0U;
    }
    entry = &SomeIp_RemoteServices[slot];
    if (ttl == 0UL) {
        if (entry->Valid == TRUE) {
            entry->Available = FALSE;
            entry->Ttl = 0UL;
        }
        return;
    }
    entry->Valid = TRUE;
    entry->Available = TRUE;
    entry->ServiceId = serviceId;
    entry->InstanceId = instanceId;
    entry->MajorVersion = majorVersion;
    entry->MinorVersion = minorVersion;
    entry->Ttl = ttl;
    entry->IpAddr = ipAddr;
    entry->Port = port;
    entry->Protocol = protocol;
    entry->AgeCycles = 0UL;
}

static Std_ReturnType SomeIpSd_SendEntry(uint8 entryType, uint16 serviceId,
                                         uint16 instanceId, uint8 majorVersion,
                                         uint8 minorVersion, uint32 ttl,
                                         uint16 eventgroupId)
{
    uint8 *frame = SomeIp_SdTxBuffer;
    uint8 *sd = &frame[SOMEIP_HEADER_LENGTH];
    uint8 *entry = &sd[8];
    uint8 *option = &sd[28];
    SomeIp_MessageHeaderType hdr;
    TcpIp_SockAddrType dest;
    PduInfoType info;
    uint8 l4Protocol = 17U;
    uint16 l4Port = 30500U;
    Std_ReturnType ret;

    hdr.serviceId = SOMEIP_SD_SERVICE_ID;
    hdr.methodId = SOMEIP_SD_METHOD_ID;
    hdr.length = 8UL + 40UL;
    hdr.clientId = 0U;
    hdr.sessionId = SomeIp_NextSessionId();
    hdr.protocolVersion = SOMEIP_PROTOCOL_VERSION;
    hdr.interfaceVersion = SOMEIP_INTERFACE_VERSION;
    hdr.messageType = SOMEIP_MSG_NOTIFICATION;
    hdr.returnCode = SOMEIP_RET_OK;
    SomeIp_EncodeHeader(frame, &hdr);

    sd[0] = 0xC0U;
    sd[1] = 0U;
    sd[2] = 0U;
    sd[3] = 0U;
    SomeIp_WriteBe32(&sd[4], SOMEIP_SD_ENTRY_SIZE);
    entry[0] = entryType;
    entry[1] = 0U;
    entry[2] = 0U;
    entry[3] = 1U;
    SomeIp_WriteBe16(&entry[4], serviceId);
    SomeIp_WriteBe16(&entry[6], instanceId);
    entry[8] = majorVersion;
    SomeIp_WriteBe24(&entry[9], ttl);
    if ((entryType == SOMEIP_SD_ENTRY_SUBSCRIBE) ||
        (entryType == SOMEIP_SD_ENTRY_SUBSCRIBE_ACK) ||
        (entryType == SOMEIP_SD_ENTRY_SUBSCRIBE_NACK)) {
        entry[12] = 0U;
        entry[13] = 0U;
        SomeIp_WriteBe16(&entry[14], eventgroupId);
    } else {
        SomeIp_WriteBe32(&entry[12], (uint32)minorVersion);
    }
    SomeIp_WriteBe32(&sd[24], SOMEIP_SD_OPTION_LEN);
    SomeIp_WriteBe16(&option[0], 0x0009U);
    option[2] = SOMEIP_SD_OPTION_IPV4_ENDPOINT;
    option[3] = 0U;
    SomeIp_WriteBe32(&option[4], TCPIP_LOCAL_IP);
    option[8] = 0U;
    option[9] = l4Protocol;
    SomeIp_WriteBe16(&option[10], l4Port);

    info.SduDataPtr = frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)(SOMEIP_HEADER_LENGTH + 40U);
    dest.addr = SomeIp_SdConfig.sdMulticastAddr;
    dest.port = SomeIp_SdConfig.sdPort;
    ret = SoAd_TransmitTo(SOMEIP_SD_PDU_ID, &info, &dest);
    if (ret == E_OK) {
        ++SomeIp_Statistics.SdTx;
    }
    return ret;
}

static Std_ReturnType SomeIpSd_HandleFrame(const PduInfoType *PduInfoPtr)
{
    SomeIp_MessageHeaderType hdr;
    const uint8 *frame = PduInfoPtr->SduDataPtr;
    const uint8 *sd;
    const uint8 *entries;
    const uint8 *option;
    uint16 payloadLen;
    uint32 entriesLen;
    uint32 optionsLen;
    uint16 entriesStart;
    uint16 optionsStart;
    uint16 entryCount;
    uint16 optCount;
    uint16 e;
    uint16 serviceId;
    uint16 instanceId;
    uint16 eventgroupId;
    uint8 entryType;
    uint8 majorVersion;
    uint32 ttl;
    uint32 ipAddr = 0UL;
    uint16 port = 0U;
    uint8 proto = 17U;
    SomeIp_ServiceRuntimeType *svc;

    if (SomeIp_ParseHeader(frame, PduInfoPtr->SduLength, &hdr,
                           &payloadLen) != E_OK) {
        ++SomeIp_Statistics.Dropped;
        return E_NOT_OK;
    }
    if ((hdr.protocolVersion != SOMEIP_PROTOCOL_VERSION) ||
        (hdr.serviceId != SOMEIP_SD_SERVICE_ID) ||
        (hdr.methodId != SOMEIP_SD_METHOD_ID) || (payloadLen < 12U)) {
        ++SomeIp_Statistics.Dropped;
        return E_NOT_OK;
    }
    sd = &frame[SOMEIP_HEADER_LENGTH];
    entriesLen = SomeIp_ReadBe32(&sd[4]);
    if ((entriesLen > (uint32)(payloadLen - 12U)) ||
        ((entriesLen % SOMEIP_SD_ENTRY_SIZE) != 0UL)) {
        ++SomeIp_Statistics.Dropped;
        return E_NOT_OK;
    }
    entriesStart = 8U;
    optionsStart = (uint16)(entriesStart + entriesLen);
    if ((uint32)optionsStart + 4UL > (uint32)payloadLen) {
        ++SomeIp_Statistics.Dropped;
        return E_NOT_OK;
    }
    optionsLen = SomeIp_ReadBe32(&sd[optionsStart]);
    if ((uint32)optionsStart + 4UL + optionsLen > (uint32)payloadLen) {
        ++SomeIp_Statistics.Dropped;
        return E_NOT_OK;
    }
    entries = &sd[entriesStart];
    entryCount = (uint16)(entriesLen / SOMEIP_SD_ENTRY_SIZE);
    optCount = (optionsLen >= SOMEIP_SD_OPTION_LEN) ? 1U : 0U;
    option = &sd[optionsStart + 4U];
    ++SomeIp_Statistics.SdRx;

    if ((optCount == 1U) &&
        (SomeIp_ReadBe16(&option[0]) == 9U) &&
        (option[2] == SOMEIP_SD_OPTION_IPV4_ENDPOINT)) {
        ipAddr = SomeIp_ReadBe32(&option[4]);
        proto = option[9];
        port = SomeIp_ReadBe16(&option[10]);
    }

    for (e = 0U; e < entryCount; ++e) {
        const uint8 *entry = &entries[(uint16)e * SOMEIP_SD_ENTRY_SIZE];

        entryType = entry[0];
        serviceId = SomeIp_ReadBe16(&entry[4]);
        instanceId = SomeIp_ReadBe16(&entry[6]);
        majorVersion = entry[8];
        ttl = SomeIp_ReadBe24(&entry[9]);
        eventgroupId = SomeIp_ReadBe16(&entry[14]);

        switch (entryType) {
        case SOMEIP_SD_ENTRY_FIND:
            svc = SomeIp_FindService(serviceId, instanceId);
            if ((svc != NULL_PTR) && (svc->Offered == TRUE)) {
                (void)SomeIpSd_SendEntry(SOMEIP_SD_ENTRY_OFFER,
                                         svc->Info.serviceId,
                                         svc->Info.instanceId,
                                         svc->Info.majorVersion,
                                         svc->Info.minorVersion, svc->Ttl, 0U);
            }
            break;
        case SOMEIP_SD_ENTRY_OFFER:
            SomeIpSd_UpdateRemote(serviceId, instanceId, majorVersion, 0U,
                                  ttl, ipAddr, port, proto);
            break;
        case SOMEIP_SD_ENTRY_SUBSCRIBE:
            svc = SomeIp_FindService(serviceId, instanceId);
            if ((svc != NULL_PTR) && (svc->Offered == TRUE) &&
                (svc->Info.isProvider == TRUE)) {
                uint8 i;
                for (i = 0U; i < SOMEIP_MAX_EVENTS; ++i) {
                    if (SomeIp_Subscriptions[i].Active == FALSE) {
                        SomeIp_Subscriptions[i].Active = TRUE;
                        SomeIp_Subscriptions[i].ServiceId = serviceId;
                        SomeIp_Subscriptions[i].InstanceId = instanceId;
                        SomeIp_Subscriptions[i].EventgroupId = eventgroupId;
                        SomeIp_Subscriptions[i].PeerServiceId = serviceId;
                        break;
                    }
                }
                (void)SomeIpSd_SendEntry(SOMEIP_SD_ENTRY_SUBSCRIBE_ACK,
                                         serviceId, instanceId,
                                         svc->Info.majorVersion, 0U, ttl,
                                         eventgroupId);
            } else {
                (void)SomeIpSd_SendEntry(SOMEIP_SD_ENTRY_SUBSCRIBE_NACK,
                                         serviceId, instanceId, majorVersion,
                                         0U, 0UL, eventgroupId);
            }
            break;
        default:
            break;
        }
    }
    return E_OK;
}

Std_ReturnType SomeIpSd_OfferService(uint16 serviceId, uint16 instanceId)
{
    SomeIp_ServiceRuntimeType *svc;
    uint8 i;

    if (SomeIp_Initialized == FALSE) {
        return E_NOT_OK;
    }
    svc = SomeIp_FindService(serviceId, instanceId);
    if (svc == NULL_PTR) {
        for (i = 0U; i < SOMEIP_MAX_SERVICES; ++i) {
            if (SomeIp_Services[i].Valid == FALSE) {
                svc = &SomeIp_Services[i];
                svc->Valid = TRUE;
                svc->Info.serviceId = serviceId;
                svc->Info.instanceId = instanceId;
                svc->Info.majorVersion = 1U;
                svc->Info.minorVersion = 0U;
                svc->Info.isProvider = TRUE;
                svc->TxPduId = SOMEIP_PDU_ID;
                svc->Ttl = SomeIp_SdConfig.ttl;
                break;
            }
        }
    }
    if (svc == NULL_PTR) {
        return E_NOT_OK;
    }
    svc->Offered = TRUE;
    svc->OfferTimer = 0U;
    svc->Ttl = SomeIp_SdConfig.ttl;
    return SomeIpSd_SendEntry(SOMEIP_SD_ENTRY_OFFER, svc->Info.serviceId,
                              svc->Info.instanceId, svc->Info.majorVersion,
                              svc->Info.minorVersion, svc->Ttl, 0U);
}

Std_ReturnType SomeIpSd_StopOfferService(uint16 serviceId, uint16 instanceId)
{
    SomeIp_ServiceRuntimeType *svc;

    if (SomeIp_Initialized == FALSE) {
        return E_NOT_OK;
    }
    svc = SomeIp_FindService(serviceId, instanceId);
    if (svc == NULL_PTR) {
        return E_NOT_OK;
    }
    svc->Offered = FALSE;
    return SomeIpSd_SendEntry(SOMEIP_SD_ENTRY_OFFER, svc->Info.serviceId,
                              svc->Info.instanceId, svc->Info.majorVersion,
                              svc->Info.minorVersion, 0UL, 0U);
}

Std_ReturnType SomeIpSd_FindService(uint16 serviceId, uint16 instanceId)
{
    uint8 major = 1U;
    SomeIp_ServiceRuntimeType *svc;

    if (SomeIp_Initialized == FALSE) {
        return E_NOT_OK;
    }
    svc = SomeIp_FindService(serviceId, instanceId);
    if (svc != NULL_PTR) {
        major = svc->Info.majorVersion;
    }
    return SomeIpSd_SendEntry(SOMEIP_SD_ENTRY_FIND, serviceId, instanceId,
                              major, 0U, 0UL, 0U);
}

Std_ReturnType SomeIpSd_SubscribeEventgroup(uint16 serviceId,
                                            uint16 instanceId,
                                            uint16 eventgroupId)
{
    uint8 major = 1U;
    SomeIp_ServiceRuntimeType *svc;

    if (SomeIp_Initialized == FALSE) {
        return E_NOT_OK;
    }
    svc = SomeIp_FindService(serviceId, instanceId);
    if (svc != NULL_PTR) {
        major = svc->Info.majorVersion;
    }
    return SomeIpSd_SendEntry(SOMEIP_SD_ENTRY_SUBSCRIBE, serviceId, instanceId,
                              major, 0U, SomeIp_SdConfig.ttl, eventgroupId);
}

Std_ReturnType SomeIpSd_IsServiceAvailable(uint16 serviceId,
                                           uint16 instanceId,
                                           boolean *available)
{
    uint8 i;

    if (available == NULL_PTR) {
        return E_NOT_OK;
    }
    *available = FALSE;
    for (i = 0U; i < SOMEIP_MAX_REMOTE_SERVICES; ++i) {
        if ((SomeIp_RemoteServices[i].Valid == TRUE) &&
            (SomeIp_RemoteServices[i].ServiceId == serviceId) &&
            (SomeIp_RemoteServices[i].InstanceId == instanceId)) {
            *available = SomeIp_RemoteServices[i].Available;
            return E_OK;
        }
    }
    return E_OK;
}

/*==============================================================================
 * 公共 API
 *============================================================================*/
void SomeIp_Init(void)
{
    uint8 i;

    SoAd_Init();
    for (i = 0U; i < SOMEIP_QUEUE_DEPTH; ++i) {
        SomeIp_QueueLength[i] = 0U;
        SomeIp_QueuePduId[i] = (uint8)SOMEIP_PDU_ID;
    }
    SomeIp_QueueHead = 0U;
    SomeIp_QueueTail = 0U;
    SomeIp_QueueCount = 0U;
    SomeIp_SessionId = 0U;

    for (i = 0U; i < SOMEIP_MAX_SERVICES; ++i) {
        SomeIp_Services[i].Valid = FALSE;
        SomeIp_Services[i].Offered = FALSE;
        SomeIp_Services[i].OfferTimer = 0U;
        SomeIp_Services[i].Ttl = SomeIp_DefaultSdConfig.ttl;
        SomeIp_Services[i].TxPduId = SOMEIP_PDU_ID;
    }
    for (i = 0U; i < (uint8)(sizeof(SomeIp_DefaultServices) /
                             sizeof(SomeIp_DefaultServices[0])); ++i) {
        SomeIp_Services[i].Valid = TRUE;
        SomeIp_Services[i].Info = SomeIp_DefaultServices[i];
        SomeIp_Services[i].TxPduId = SOMEIP_PDU_ID;
    }
    for (i = 0U; i < SOMEIP_MAX_METHODS; ++i) {
        SomeIp_Methods[i].Valid = FALSE;
        SomeIp_MethodHandlers[i].Valid = FALSE;
        SomeIp_MethodHandlers[i].Handler = NULL_PTR;
        SomeIp_ResponseHandlers[i].Valid = FALSE;
        SomeIp_ResponseHandlers[i].Handler = NULL_PTR;
    }
    for (i = 0U; i < SOMEIP_MAX_EVENTS; ++i) {
        SomeIp_EventHandlers[i].Valid = FALSE;
        SomeIp_EventHandlers[i].Handler = NULL_PTR;
        SomeIp_Subscriptions[i].Active = FALSE;
    }
    for (i = 0U; i < SOMEIP_MAX_PENDING; ++i) {
        SomeIp_Pending[i].Active = FALSE;
        SomeIp_Pending[i].Timer = 0U;
    }
    for (i = 0U; i < SOMEIP_MAX_REMOTE_SERVICES; ++i) {
        SomeIp_RemoteServices[i].Valid = FALSE;
        SomeIp_RemoteServices[i].Available = FALSE;
        SomeIp_RemoteServices[i].AgeCycles = 0UL;
    }
    SomeIp_SdConfig = SomeIp_DefaultSdConfig;
    SomeIp_Statistics.TxMessages = 0UL;
    SomeIp_Statistics.RxMessages = 0UL;
    SomeIp_Statistics.RequestsHandled = 0UL;
    SomeIp_Statistics.ResponsesMatched = 0UL;
    SomeIp_Statistics.NotificationsReceived = 0UL;
    SomeIp_Statistics.SdTx = 0UL;
    SomeIp_Statistics.SdRx = 0UL;
    SomeIp_Statistics.VersionErrors = 0UL;
    SomeIp_Statistics.ErrorResponses = 0UL;
    SomeIp_Statistics.Dropped = 0UL;
    SomeIp_Statistics.PendingTimeouts = 0UL;
    SomeIp_Statistics.TpSegmentsSent = 0UL;
    SomeIp_Statistics.TpSegmentsReceived = 0UL;
    SomeIp_Statistics.TpReassemblies = 0UL;
    SomeIp_Statistics.TpTimeouts = 0UL;
    SomeIp_Statistics.TpDrops = 0UL;
    for (i = 0U; i < SOMEIP_TP_SLOTS; ++i) {
        SomeIp_TpSlots[i].Active = FALSE;
        SomeIp_TpSlots[i].Received = 0U;
        SomeIp_TpSlots[i].Timer = 0U;
    }
    SomeIp_Initialized = TRUE;
    (void)SoAd_RegisterRxHandler(SOMEIP_SD_PDU_ID, SomeIp_SoAdRxHandler);
    (void)SoAd_RegisterRxHandler(SOMEIP_PDU_ID, SomeIp_SoAdRxHandler);
}

void SomeIp_MainFunction(void)
{
    uint8 retries;
    uint8 i;
    uint16 offerCycles;
    uint16 period = (uint16)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;

    if (SomeIp_Initialized == FALSE) {
        return;
    }
    if (period == 0U) {
        period = 1U;
    }

    retries = 0U;
    while ((SomeIp_QueueCount > 0U) && (retries < SOMEIP_QUEUE_DEPTH)) {
        if (SomeIp_TransmitFrame(SomeIp_QueuePduId[SomeIp_QueueTail],
                                 SomeIp_Queue[SomeIp_QueueTail],
                                 SomeIp_QueueLength[SomeIp_QueueTail]) != E_OK) {
            break;
        }
        SomeIp_QueueTail =
            (uint8)((SomeIp_QueueTail + 1U) % SOMEIP_QUEUE_DEPTH);
        --SomeIp_QueueCount;
        ++retries;
    }

    /* 请求响应超时处理。 */
    for (i = 0U; i < SOMEIP_MAX_PENDING; ++i) {
        if (SomeIp_Pending[i].Active == FALSE) {
            continue;
        }
        if (SomeIp_Pending[i].Timer > 0U) {
            --SomeIp_Pending[i].Timer;
        }
        if (SomeIp_Pending[i].Timer == 0U) {
            SomeIp_MessageHeaderType hdr;
            SomeIp_ResponseHandlerEntryType *rh;

            SomeIp_Pending[i].Active = FALSE;
            ++SomeIp_Statistics.PendingTimeouts;
            hdr.serviceId = SomeIp_Pending[i].ServiceId;
            hdr.methodId = SomeIp_Pending[i].MethodId;
            hdr.length = 8UL;
            hdr.clientId = SomeIp_Pending[i].ClientId;
            hdr.sessionId = SomeIp_Pending[i].SessionId;
            hdr.protocolVersion = SOMEIP_PROTOCOL_VERSION;
            hdr.interfaceVersion = SomeIp_InterfaceVersionOf(hdr.serviceId);
            hdr.messageType = SOMEIP_MSG_ERROR;
            hdr.returnCode = SOMEIP_RET_TIMEOUT;
            rh = SomeIp_FindResponseHandler(hdr.serviceId, hdr.methodId);
            if ((rh != NULL_PTR) && (rh->Handler != NULL_PTR)) {
                rh->Handler(&hdr, NULL_PTR, 0U);
            }
        }
    }

    /* 远端服务 TTL 老化。 */
    for (i = 0U; i < SOMEIP_MAX_REMOTE_SERVICES; ++i) {
        if ((SomeIp_RemoteServices[i].Valid == TRUE) &&
            (SomeIp_RemoteServices[i].Available == TRUE) &&
            (SomeIp_RemoteServices[i].Ttl > 0UL)) {
            SomeIp_RemoteServices[i].AgeCycles++;
            if (((uint64)SomeIp_RemoteServices[i].AgeCycles *
                 (uint64)period) >
                ((uint64)SomeIp_RemoteServices[i].Ttl * 1000ULL)) {
                SomeIp_RemoteServices[i].Available = FALSE;
            }
        }
    }

    /* TP 重组超时清理。 */
    for (i = 0U; i < SOMEIP_TP_SLOTS; ++i) {
        if (SomeIp_TpSlots[i].Active != FALSE) {
            if (SomeIp_TpSlots[i].Timer > 0U) {
                --SomeIp_TpSlots[i].Timer;
            }
            if (SomeIp_TpSlots[i].Timer == 0U) {
                SomeIp_TpSlots[i].Active = FALSE;
                ++SomeIp_Statistics.TpTimeouts;
            }
        }
    }

    /* 周期 OfferService。 */
    offerCycles = (uint16)(SomeIp_SdConfig.offerInterval / period);
    if (offerCycles == 0U) {
        offerCycles = 1U;
    }
    for (i = 0U; i < SOMEIP_MAX_SERVICES; ++i) {
        if ((SomeIp_Services[i].Valid == TRUE) &&
            (SomeIp_Services[i].Offered == TRUE)) {
            ++SomeIp_Services[i].OfferTimer;
            if (SomeIp_Services[i].OfferTimer >= offerCycles) {
                SomeIp_Services[i].OfferTimer = 0U;
                (void)SomeIpSd_SendEntry(SOMEIP_SD_ENTRY_OFFER,
                                         SomeIp_Services[i].Info.serviceId,
                                         SomeIp_Services[i].Info.instanceId,
                                         SomeIp_Services[i].Info.majorVersion,
                                         SomeIp_Services[i].Info.minorVersion,
                                         SomeIp_Services[i].Ttl, 0U);
            }
        }
    }
    SoAd_MainFunction();
}

Std_ReturnType SomeIp_Send(uint16 serviceId, uint16 methodId,
                           const uint8 *payload, uint16 len)
{
    return SomeIp_SendMessage(serviceId, methodId, SOMEIP_MSG_REQUEST,
                              payload, len);
}

Std_ReturnType SomeIp_SendMessage(uint16 serviceId, uint16 methodId,
                                  SomeIp_MessageTypeType messageType,
                                  const uint8 *payload, uint16 len)
{
    uint16 frameLength;
    uint16 i;
    Std_ReturnType result;
    SomeIp_MessageHeaderType hdr;

    if (SomeIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((payload == NULL_PTR) && (len > 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (len > SOMEIP_MAX_PAYLOAD) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if ((messageType != SOMEIP_MSG_REQUEST) &&
        (messageType != SOMEIP_MSG_REQUEST_NO_RETURN) &&
        (messageType != SOMEIP_MSG_NOTIFICATION) &&
        (messageType != SOMEIP_MSG_RESPONSE) &&
        (messageType != SOMEIP_MSG_ERROR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    hdr.serviceId = serviceId;
    hdr.methodId = methodId;
    hdr.length = 8UL + (uint32)len;
    hdr.clientId = SOMEIP_CLIENT_ID;
    hdr.sessionId = SomeIp_NextSessionId();
    hdr.protocolVersion = SOMEIP_PROTOCOL_VERSION;
    hdr.interfaceVersion = SomeIp_InterfaceVersionOf(serviceId);
    hdr.messageType = (uint8)messageType;
    hdr.returnCode = SOMEIP_RET_OK;
    SomeIp_EncodeHeader(SomeIp_TxBuffer, &hdr);
    for (i = 0U; i < len; ++i) {
        SomeIp_TxBuffer[SOMEIP_HEADER_LENGTH + i] = payload[i];
    }
    frameLength = (uint16)(SOMEIP_HEADER_LENGTH + len);
    result = SomeIp_TransmitOrQueue((uint8)SomeIp_TxPduOf(serviceId, methodId),
                                    SomeIp_TxBuffer, frameLength);
    if (result == E_OK) {
        ++SomeIp_Statistics.TxMessages;
    }
    return result;
}

Std_ReturnType SomeIp_Receive(const uint8 *frame, uint16 len,
                              uint16 *serviceId, uint16 *methodId,
                              uint8 *payload, uint16 capacity,
                              uint16 *payloadLen)
{
    uint32 messageLength;
    uint16 dataLength;
    uint16 i;

    if ((frame == NULL_PTR) || (serviceId == NULL_PTR) ||
        (methodId == NULL_PTR) || (payloadLen == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (len < SOMEIP_HEADER_LENGTH) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    messageLength = SomeIp_ReadBe32(&frame[4]);
    if ((messageLength < 8UL) ||
        (messageLength > ((uint32)len - 8UL))) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    dataLength = (uint16)(messageLength - 8UL);
    if (dataLength > capacity) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if ((dataLength > 0U) && (payload == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (frame[12] != SOMEIP_PROTOCOL_VERSION) {
        return E_NOT_OK;
    }
    *serviceId = SomeIp_ReadBe16(&frame[0]);
    *methodId = SomeIp_ReadBe16(&frame[2]);
    for (i = 0U; i < dataLength; ++i) {
        payload[i] = frame[SOMEIP_HEADER_LENGTH + i];
    }
    *payloadLen = dataLength;
    return E_OK;
}

Std_ReturnType SomeIp_SendRequest(uint16 serviceId, uint16 methodId,
                                  const uint8 *pPayload, uint16 payloadLen,
                                  uint16 clientId, uint16 sessionId)
{
    uint8 i;
    SomeIp_PendingType *pending = NULL_PTR;
    uint8 msgType = SOMEIP_MSG_REQUEST;
    Std_ReturnType ret;

    if (SomeIp_Initialized == FALSE) {
        return E_NOT_OK;
    }
    if ((pPayload == NULL_PTR) && (payloadLen > 0U)) {
        return E_NOT_OK;
    }
    if (payloadLen > SOMEIP_MAX_PAYLOAD) {
        return E_NOT_OK;
    }
    for (i = 0U; i < SOMEIP_MAX_METHODS; ++i) {
        if ((SomeIp_Methods[i].Valid == TRUE) &&
            (SomeIp_Methods[i].ServiceId == serviceId) &&
            (SomeIp_Methods[i].MethodId == methodId)) {
            msgType = SomeIp_Methods[i].MsgType;
            break;
        }
    }
    pending = NULL_PTR;
    if (msgType == SOMEIP_MSG_REQUEST) {
        pending = SomeIp_FindPending(serviceId, methodId, clientId, sessionId);
        if (pending == NULL_PTR) {
            for (i = 0U; i < SOMEIP_MAX_PENDING; ++i) {
                if (SomeIp_Pending[i].Active == FALSE) {
                    pending = &SomeIp_Pending[i];
                    break;
                }
            }
        }
        if (pending == NULL_PTR) {
            return E_NOT_OK;
        }
        pending->Active = TRUE;
        pending->ServiceId = serviceId;
        pending->MethodId = methodId;
        pending->ClientId = clientId;
        pending->SessionId = sessionId;
        pending->Timer = SOMEIP_REQUEST_TIMEOUT_CYCLES;
    }
    ret = SomeIp_SendFrame(serviceId, methodId, msgType, clientId, sessionId,
                           SomeIp_InterfaceVersionOf(serviceId),
                           SOMEIP_RET_OK, pPayload, payloadLen);
    if (ret == E_OK) {
        ++SomeIp_Statistics.TxMessages;
    } else if ((msgType == SOMEIP_MSG_REQUEST) && (pending != NULL_PTR)) {
        pending->Active = FALSE;
    }
    return ret;
}

Std_ReturnType SomeIp_SendResponse(uint16 serviceId, uint16 methodId,
                                   const uint8 *pPayload, uint16 payloadLen,
                                   uint16 clientId, uint16 sessionId,
                                   uint8 returnCode)
{
    Std_ReturnType ret;

    if (SomeIp_Initialized == FALSE) {
        return E_NOT_OK;
    }
    if ((pPayload == NULL_PTR) && (payloadLen > 0U)) {
        return E_NOT_OK;
    }
    ret = SomeIp_SendFrame(serviceId, methodId, SOMEIP_MSG_RESPONSE, clientId,
                           sessionId, SomeIp_InterfaceVersionOf(serviceId),
                           returnCode, pPayload, payloadLen);
    if (ret == E_OK) {
        ++SomeIp_Statistics.TxMessages;
    }
    return ret;
}

Std_ReturnType SomeIp_SendNotification(uint16 serviceId, uint16 eventId,
                                       const uint8 *pPayload,
                                       uint16 payloadLen)
{
    Std_ReturnType ret;

    if (SomeIp_Initialized == FALSE) {
        return E_NOT_OK;
    }
    if ((pPayload == NULL_PTR) && (payloadLen > 0U)) {
        return E_NOT_OK;
    }
    ret = SomeIp_SendFrame(serviceId, eventId, SOMEIP_MSG_NOTIFICATION,
                           SOMEIP_CLIENT_ID, SomeIp_NextSessionId(),
                           SomeIp_InterfaceVersionOf(serviceId),
                           SOMEIP_RET_OK, pPayload, payloadLen);
    if (ret == E_OK) {
        ++SomeIp_Statistics.TxMessages;
    }
    return ret;
}

Std_ReturnType SomeIp_SendTpMessage(uint16 serviceId, uint16 methodId,
                                    SomeIp_MessageTypeType messageType,
                                    const uint8 *pPayload, uint16 payloadLen,
                                    uint16 clientId, uint16 sessionId)
{
    uint16 offset = 0U;
    uint16 idx;

    if (SomeIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((pPayload == NULL_PTR) && (payloadLen > 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((payloadLen == 0U) || (payloadLen > SOMEIP_TP_MAX_MESSAGE) ||
        ((payloadLen % 16U) != 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    while (offset < payloadLen) {
        SomeIp_MessageHeaderType hdr;
        uint16 chunk = (uint16)(payloadLen - offset);
        uint32 tpWord;
        uint16 frameLen;

        if (chunk > SOMEIP_TP_MAX_SEGMENT) {
            chunk = SOMEIP_TP_MAX_SEGMENT;
        }
        hdr.serviceId = serviceId;
        hdr.methodId = methodId;
        hdr.length = 8UL + (uint32)SOMEIP_TP_HEADER_LENGTH + (uint32)chunk;
        hdr.clientId = clientId;
        hdr.sessionId = sessionId;
        hdr.protocolVersion = SOMEIP_PROTOCOL_VERSION;
        hdr.interfaceVersion = SomeIp_InterfaceVersionOf(serviceId);
        hdr.messageType = (uint8)((uint8)messageType | SOMEIP_MSG_TP_FLAG);
        hdr.returnCode = SOMEIP_RET_OK;
        SomeIp_EncodeHeader(SomeIp_TxBuffer, &hdr);
        tpWord = (((uint32)(offset / 16U)) << 4U) |
                 (((offset + chunk) < payloadLen) ? 1UL : 0UL);
        SomeIp_WriteBe32(&SomeIp_TxBuffer[SOMEIP_HEADER_LENGTH], tpWord);
        for (idx = 0U; idx < chunk; ++idx) {
            SomeIp_TxBuffer[SOMEIP_HEADER_LENGTH +
                            SOMEIP_TP_HEADER_LENGTH + idx] =
                pPayload[offset + idx];
        }
        frameLen = (uint16)(SOMEIP_HEADER_LENGTH + SOMEIP_TP_HEADER_LENGTH +
                            chunk);
        if (SomeIp_TransmitOrQueue(
                (uint8)SomeIp_TxPduOf(serviceId, methodId),
                SomeIp_TxBuffer, frameLen) != E_OK) {
            return E_NOT_OK;
        }
        ++SomeIp_Statistics.TpSegmentsSent;
        offset = (uint16)(offset + chunk);
    }
    ++SomeIp_Statistics.TxMessages;
    return E_OK;
}

Std_ReturnType SomeIp_RxIndication(PduIdType RxPduId,
                                   const PduInfoType *PduInfoPtr)
{
    SomeIp_MessageHeaderType hdr;
    const uint8 *payload;
    uint16 payloadLen;
    SomeIp_ServiceRuntimeType *svc;

    if ((SomeIp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        return E_NOT_OK;
    }
    if (RxPduId == SOMEIP_SD_PDU_ID) {
        return SomeIpSd_HandleFrame(PduInfoPtr);
    }
    if (SomeIp_ParseHeader(PduInfoPtr->SduDataPtr, PduInfoPtr->SduLength,
                           &hdr, &payloadLen) != E_OK) {
        ++SomeIp_Statistics.Dropped;
        return E_NOT_OK;
    }
    if ((hdr.serviceId == SOMEIP_SD_SERVICE_ID) &&
        (hdr.methodId == SOMEIP_SD_METHOD_ID)) {
        return SomeIpSd_HandleFrame(PduInfoPtr);
    }
    if (hdr.protocolVersion != SOMEIP_PROTOCOL_VERSION) {
        ++SomeIp_Statistics.VersionErrors;
        ++SomeIp_Statistics.Dropped;
        (void)SomeIp_SendError(hdr.serviceId, hdr.methodId, hdr.clientId,
                               hdr.sessionId, hdr.interfaceVersion,
                               SOMEIP_RET_WRONG_PROTOCOL_VER);
        return E_NOT_OK;
    }
    payload = &PduInfoPtr->SduDataPtr[SOMEIP_HEADER_LENGTH];
    if (((uint8)hdr.messageType & SOMEIP_MSG_TP_FLAG) != 0U) {
        uint32 tpWord;
        uint16 dataLen;
        uint16 segOffset;
        boolean more;
        SomeIp_TpSlotType *slot = NULL_PTR;
        uint8 i;

        if (payloadLen < SOMEIP_TP_HEADER_LENGTH) {
            ++SomeIp_Statistics.TpDrops;
            return E_NOT_OK;
        }
        tpWord = SomeIp_ReadBe32(payload);
        segOffset = (uint16)(((tpWord >> 4U) & 0x0FFFFFFFUL) * 16UL);
        more = ((tpWord & 1UL) != 0UL) ? TRUE : FALSE;
        dataLen = (uint16)(payloadLen - SOMEIP_TP_HEADER_LENGTH);
        if (((uint32)segOffset + (uint32)dataLen > (uint32)SOMEIP_TP_MAX_MESSAGE)) {
            ++SomeIp_Statistics.TpDrops;
            return E_NOT_OK;
        }
        for (i = 0U; i < SOMEIP_TP_SLOTS; ++i) {
            if ((SomeIp_TpSlots[i].Active != FALSE) &&
                (SomeIp_TpSlots[i].ServiceId == hdr.serviceId) &&
                (SomeIp_TpSlots[i].MethodId == hdr.methodId) &&
                (SomeIp_TpSlots[i].ClientId == hdr.clientId) &&
                (SomeIp_TpSlots[i].SessionId == hdr.sessionId)) {
                slot = &SomeIp_TpSlots[i];
                break;
            }
        }
        if (slot == NULL_PTR) {
            for (i = 0U; i < SOMEIP_TP_SLOTS; ++i) {
                if (SomeIp_TpSlots[i].Active == FALSE) {
                    slot = &SomeIp_TpSlots[i];
                    break;
                }
            }
        }
        if (slot == NULL_PTR) {
            ++SomeIp_Statistics.TpDrops;
            return E_NOT_OK;
        }
        if (slot->Active == FALSE) {
            slot->Active = TRUE;
            slot->ServiceId = hdr.serviceId;
            slot->MethodId = hdr.methodId;
            slot->ClientId = hdr.clientId;
            slot->SessionId = hdr.sessionId;
            slot->MessageType = (uint8)(hdr.messageType &
                                        (uint8)(~SOMEIP_MSG_TP_FLAG));
            slot->InterfaceVersion = hdr.interfaceVersion;
            slot->ReturnCode = hdr.returnCode;
            slot->Received = 0U;
        }
        if (segOffset != slot->Received) {
            if (segOffset == 0U) {
                slot->Received = 0U;
            } else {
                ++SomeIp_Statistics.TpDrops;
                return E_NOT_OK;
            }
        }
        {
            uint16 k;
            for (k = 0U; k < dataLen; ++k) {
                slot->Buffer[slot->Received + k] =
                    payload[SOMEIP_TP_HEADER_LENGTH + k];
            }
        }
        slot->Received = (uint16)(slot->Received + dataLen);
        slot->Timer = SOMEIP_REQUEST_TIMEOUT_CYCLES;
        ++SomeIp_Statistics.TpSegmentsReceived;
        if (more != FALSE) {
            return E_OK;
        }
        {
            SomeIp_MessageHeaderType finalHdr = hdr;
            PduInfoType finalInfo;
            uint16 frameLen;
            uint16 k;

            finalHdr.messageType = (uint8)(hdr.messageType &
                                           (uint8)(~SOMEIP_MSG_TP_FLAG));
            finalHdr.length = 8UL + (uint32)slot->Received;
            SomeIp_EncodeHeader(SomeIp_TpRxBuffer, &finalHdr);
            for (k = 0U; k < slot->Received; ++k) {
                SomeIp_TpRxBuffer[SOMEIP_HEADER_LENGTH + k] =
                    slot->Buffer[k];
            }
            frameLen = (uint16)(SOMEIP_HEADER_LENGTH + slot->Received);
            finalInfo.SduDataPtr = SomeIp_TpRxBuffer;
            finalInfo.SduMetaDataPtr = NULL_PTR;
            finalInfo.SduLength = frameLen;
            slot->Active = FALSE;
            slot->Received = 0U;
            ++SomeIp_Statistics.TpReassemblies;
            return SomeIp_RxIndication(SOMEIP_PDU_ID, &finalInfo);
        }
    }
    ++SomeIp_Statistics.RxMessages;
    svc = SomeIp_FindServiceByService(hdr.serviceId);

    if ((hdr.messageType == SOMEIP_MSG_REQUEST) ||
        (hdr.messageType == SOMEIP_MSG_REQUEST_NO_RETURN)) {
        SomeIp_MethodHandlerEntryType *mh;
        uint16 responseLen = 0U;
        Std_ReturnType handlerRet;

        if ((svc == NULL_PTR) || (svc->Info.isProvider == FALSE)) {
            (void)SomeIp_SendError(hdr.serviceId, hdr.methodId,
                                   hdr.clientId, hdr.sessionId,
                                   svc != NULL_PTR
                                       ? svc->Info.majorVersion
                                       : SOMEIP_INTERFACE_VERSION,
                                   SOMEIP_RET_UNKNOWN_SERVICE);
            return E_OK;
        }
        if (hdr.interfaceVersion != svc->Info.majorVersion) {
            ++SomeIp_Statistics.VersionErrors;
            (void)SomeIp_SendError(hdr.serviceId, hdr.methodId,
                                   hdr.clientId, hdr.sessionId,
                                   svc->Info.majorVersion,
                                   SOMEIP_RET_WRONG_INTERFACE_VER);
            return E_OK;
        }
        mh = SomeIp_FindMethodHandler(hdr.serviceId, hdr.methodId);
        if ((mh == NULL_PTR) || (mh->Handler == NULL_PTR)) {
            (void)SomeIp_SendError(hdr.serviceId, hdr.methodId,
                                   hdr.clientId, hdr.sessionId,
                                   svc->Info.majorVersion,
                                   SOMEIP_RET_NOT_READY);
            return E_OK;
        }
        handlerRet = mh->Handler(&hdr, payload, payloadLen,
                                 SomeIp_ResponseBuffer,
                                 SOMEIP_MAX_PAYLOAD, &responseLen);
        ++SomeIp_Statistics.RequestsHandled;
        if (hdr.messageType == SOMEIP_MSG_REQUEST) {
            if (handlerRet == E_OK) {
                (void)SomeIp_SendResponse(hdr.serviceId, hdr.methodId,
                                          SomeIp_ResponseBuffer, responseLen,
                                          hdr.clientId, hdr.sessionId,
                                          SOMEIP_RET_OK);
            } else {
                (void)SomeIp_SendResponse(hdr.serviceId, hdr.methodId,
                                          NULL_PTR, 0U, hdr.clientId,
                                          hdr.sessionId, SOMEIP_RET_NOT_OK);
            }
        }
        return E_OK;
    }

    if ((hdr.messageType == SOMEIP_MSG_RESPONSE) ||
        (hdr.messageType == SOMEIP_MSG_ERROR)) {
        SomeIp_PendingType *pending;
        SomeIp_ResponseHandlerEntryType *rh;

        if ((svc != NULL_PTR) &&
            (hdr.interfaceVersion != svc->Info.majorVersion)) {
            ++SomeIp_Statistics.VersionErrors;
            ++SomeIp_Statistics.Dropped;
            return E_OK;
        }
        pending = SomeIp_FindPending(hdr.serviceId, hdr.methodId,
                                     hdr.clientId, hdr.sessionId);
        if (pending == NULL_PTR) {
            ++SomeIp_Statistics.Dropped;
            return E_OK;
        }
        pending->Active = FALSE;
        ++SomeIp_Statistics.ResponsesMatched;
        rh = SomeIp_FindResponseHandler(hdr.serviceId, hdr.methodId);
        if ((rh != NULL_PTR) && (rh->Handler != NULL_PTR)) {
            rh->Handler(&hdr, payload, payloadLen);
        }
        return E_OK;
    }

    if (hdr.messageType == SOMEIP_MSG_NOTIFICATION) {
        SomeIp_EventHandlerEntryType *eh;

        if ((svc != NULL_PTR) &&
            (hdr.interfaceVersion != svc->Info.majorVersion)) {
            ++SomeIp_Statistics.VersionErrors;
            ++SomeIp_Statistics.Dropped;
            return E_OK;
        }
        ++SomeIp_Statistics.NotificationsReceived;
        eh = SomeIp_FindEventHandler(hdr.serviceId, hdr.methodId);
        if ((eh != NULL_PTR) && (eh->Handler != NULL_PTR)) {
            eh->Handler(&hdr, payload, payloadLen);
        }
        return E_OK;
    }
    ++SomeIp_Statistics.Dropped;
    return E_NOT_OK;
}

Std_ReturnType SomeIp_RegisterService(
    const SomeIp_ServiceInstanceType *service, PduIdType txPduId)
{
    uint8 i;
    SomeIp_ServiceRuntimeType *svc;

    if (service == NULL_PTR) {
        return E_NOT_OK;
    }
    svc = SomeIp_FindService(service->serviceId, service->instanceId);
    if (svc == NULL_PTR) {
        for (i = 0U; i < SOMEIP_MAX_SERVICES; ++i) {
            if (SomeIp_Services[i].Valid == FALSE) {
                svc = &SomeIp_Services[i];
                break;
            }
        }
    }
    if (svc == NULL_PTR) {
        return E_NOT_OK;
    }
    svc->Valid = TRUE;
    svc->Info = *service;
    svc->TxPduId = txPduId;
    if (svc->Ttl == 0UL) {
        svc->Ttl = SomeIp_SdConfig.ttl;
    }
    return E_OK;
}

Std_ReturnType SomeIp_RegisterMethodConfig(uint16 serviceId, uint16 methodId,
                                           uint8 msgType, PduIdType txPduId)
{
    uint8 i;
    SomeIp_MethodRuntimeType *entry = NULL_PTR;

    for (i = 0U; i < SOMEIP_MAX_METHODS; ++i) {
        if ((SomeIp_Methods[i].Valid == TRUE) &&
            (SomeIp_Methods[i].ServiceId == serviceId) &&
            (SomeIp_Methods[i].MethodId == methodId)) {
            entry = &SomeIp_Methods[i];
            break;
        }
        if ((SomeIp_Methods[i].Valid == FALSE) && (entry == NULL_PTR)) {
            entry = &SomeIp_Methods[i];
        }
    }
    if (entry == NULL_PTR) {
        return E_NOT_OK;
    }
    entry->Valid = TRUE;
    entry->ServiceId = serviceId;
    entry->MethodId = methodId;
    entry->MsgType = msgType;
    entry->TxPduId = txPduId;
    return E_OK;
}

Std_ReturnType SomeIp_RegisterMethodHandler(
    uint16 serviceId, uint16 methodId, SomeIp_MethodHandlerType handler)
{
    uint8 i;
    SomeIp_MethodHandlerEntryType *entry = NULL_PTR;

    for (i = 0U; i < SOMEIP_MAX_METHODS; ++i) {
        if ((SomeIp_MethodHandlers[i].Valid == TRUE) &&
            (SomeIp_MethodHandlers[i].ServiceId == serviceId) &&
            (SomeIp_MethodHandlers[i].MethodId == methodId)) {
            entry = &SomeIp_MethodHandlers[i];
            break;
        }
        if ((SomeIp_MethodHandlers[i].Valid == FALSE) &&
            (entry == NULL_PTR)) {
            entry = &SomeIp_MethodHandlers[i];
        }
    }
    if (entry == NULL_PTR) {
        return E_NOT_OK;
    }
    entry->Valid = TRUE;
    entry->ServiceId = serviceId;
    entry->MethodId = methodId;
    entry->Handler = handler;
    return E_OK;
}

Std_ReturnType SomeIp_RegisterResponseHandler(
    uint16 serviceId, uint16 methodId, SomeIp_ResponseHandlerType handler)
{
    uint8 i;
    SomeIp_ResponseHandlerEntryType *entry = NULL_PTR;

    for (i = 0U; i < SOMEIP_MAX_METHODS; ++i) {
        if ((SomeIp_ResponseHandlers[i].Valid == TRUE) &&
            (SomeIp_ResponseHandlers[i].ServiceId == serviceId) &&
            (SomeIp_ResponseHandlers[i].MethodId == methodId)) {
            entry = &SomeIp_ResponseHandlers[i];
            break;
        }
        if ((SomeIp_ResponseHandlers[i].Valid == FALSE) &&
            (entry == NULL_PTR)) {
            entry = &SomeIp_ResponseHandlers[i];
        }
    }
    if (entry == NULL_PTR) {
        return E_NOT_OK;
    }
    entry->Valid = TRUE;
    entry->ServiceId = serviceId;
    entry->MethodId = methodId;
    entry->Handler = handler;
    return E_OK;
}

Std_ReturnType SomeIp_RegisterEventHandler(
    uint16 serviceId, uint16 eventId, SomeIp_NotifyHandlerType handler)
{
    uint8 i;
    SomeIp_EventHandlerEntryType *entry = NULL_PTR;

    for (i = 0U; i < SOMEIP_MAX_EVENTS; ++i) {
        if ((SomeIp_EventHandlers[i].Valid == TRUE) &&
            (SomeIp_EventHandlers[i].ServiceId == serviceId) &&
            (SomeIp_EventHandlers[i].EventId == eventId)) {
            entry = &SomeIp_EventHandlers[i];
            break;
        }
        if ((SomeIp_EventHandlers[i].Valid == FALSE) &&
            (entry == NULL_PTR)) {
            entry = &SomeIp_EventHandlers[i];
        }
    }
    if (entry == NULL_PTR) {
        return E_NOT_OK;
    }
    entry->Valid = TRUE;
    entry->ServiceId = serviceId;
    entry->EventId = eventId;
    entry->Handler = handler;
    return E_OK;
}

Std_ReturnType SomeIp_GetPendingCount(uint8 *count)
{
    uint8 i;
    uint8 active = 0U;

    if (count == NULL_PTR) {
        return E_NOT_OK;
    }
    for (i = 0U; i < SOMEIP_MAX_PENDING; ++i) {
        if (SomeIp_Pending[i].Active == TRUE) {
            ++active;
        }
    }
    *count = active;
    return E_OK;
}

Std_ReturnType SomeIp_GetStatistics(SomeIp_StatisticsType *stats)
{
    if (stats == NULL_PTR) {
        return E_NOT_OK;
    }
    *stats = SomeIp_Statistics;
    return E_OK;
}

void SomeIp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_SOMEIP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
