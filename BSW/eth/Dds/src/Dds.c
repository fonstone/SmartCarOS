/**
 * @file    Dds.c
 * @brief   Dds 实现：主题 QoS + Writer/Reader 历史队列 + RTPS 序列化。
 */

#include "Dds.h"
#include "TcpIp.h"
#include "Det.h"

#include <string.h>

typedef struct Dds_SampleType_tag {
    uint8  Data[DDS_MAX_SAMPLE_SIZE];
    uint16 Length;
    uint32 Sequence;
} Dds_SampleType;

typedef struct Dds_TopicType_tag {
    char        Name[24];
    Dds_QosType Qos;
    uint8       Data[DDS_MAX_SAMPLE_SIZE];
    uint16      Length;
    uint32      Sequence;
    uint32      IdleCycles;
    boolean     Pending;
} Dds_TopicType;

typedef struct Dds_SubscriberType_tag {
    uint16           TopicId;
    Dds_CallbackType Callback;
    boolean          Active;
} Dds_SubscriberType;

typedef struct Dds_WriterType_tag {
    boolean       Used;
    uint16        TopicId;
    Dds_QosType   Qos;
    Dds_SampleType History[DDS_MAX_HISTORY_DEPTH];
    uint8         Head;
    uint8         Tail;
    uint8         Count;
} Dds_WriterType;

typedef struct Dds_RemoteEndpointType_tag {
    boolean Valid;
    uint8   GuidPrefix[12];
    boolean IsWriter;
    uint16  TopicId;
    uint8   EntityId;
    uint8   Reliability;
} Dds_RemoteEndpointType;

#define DDS_MAX_REMOTE_PARTICIPANTS ((uint8)4U)
#define DDS_MAX_REMOTE_ENDPOINTS    ((uint8)8U)
#define DDS_RTPS_HEADER_SIZE        ((uint16)20U)
#define DDS_RTPS_SUBMESSAGE_HEADER  ((uint16)4U)
#define DDS_RTPS_SUB_SPDP           ((uint8)0x01U)
#define DDS_RTPS_SUB_SEDP           ((uint8)0x02U)
#define DDS_RTPS_SUB_HEARTBEAT      ((uint8)0x07U)
#define DDS_RTPS_SUB_ACKNACK        ((uint8)0x08U)
#define DDS_RTPS_SUB_DATA           ((uint8)0x15U)
#define DDS_RTPS_MAX_FRAME          ((uint16)160U)
#define DDS_RTPS_DEFAULT_MULTICAST  TCPIP_IPV4(239U, 255U, 0U, 1U)
#define DDS_RTPS_DISCOVERY_PORT     ((uint16)7400U)
#define DDS_RTPS_ANNOUNCE_CYCLES    ((uint32)100U)

typedef struct Dds_ReaderType_tag {
    boolean       Used;
    uint16        TopicId;
    Dds_QosType   Qos;
    Dds_SampleType History[DDS_MAX_HISTORY_DEPTH];
    uint8         Head;
    uint8         Tail;
    uint8         Count;
    boolean       DeadlineReported;
} Dds_ReaderType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Dds_TopicType Dds_Topics[DDS_MAX_TOPICS];
static Dds_SubscriberType Dds_Subscribers[DDS_MAX_SUBSCRIBERS];
static Dds_WriterType Dds_Writers[DDS_MAX_WRITERS];
static Dds_ReaderType Dds_Readers[DDS_MAX_READERS];
static Dds_RtpsParticipantType Dds_RemoteParticipants[DDS_MAX_REMOTE_PARTICIPANTS];
static Dds_RemoteEndpointType Dds_RemoteEndpoints[DDS_MAX_REMOTE_ENDPOINTS];
static Dds_StatisticsType Dds_Statistics;
static uint8 Dds_LocalPrefix[12];
static uint32 Dds_LocalAddr;
static uint16 Dds_LocalPort;
static uint16 Dds_LocalSockPort;
static TcpIp_SockIdType Dds_RtpsSock;
static boolean Dds_RtpsConfigured;
static boolean Dds_RtpsEnabled;
static uint32 Dds_AnnounceTimer;
static uint8 Dds_LastRtpsFrame[DDS_RTPS_MAX_FRAME];
static uint16 Dds_LastRtpsFrameLength;
static boolean Dds_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static Std_ReturnType Dds_RtpsTransmitFrame(const uint8 *Frame, uint16 Len);

static void Dds_DefaultQos(Dds_QosType *qos)
{
    qos->reliability = DDS_RELIABILITY_BEST_EFFORT;
    qos->historyDepth = 1U;
    qos->deadlineMs = 0UL;
    qos->livelinessLeaseMs = 0UL;
    qos->durable = FALSE;
}

static void Dds_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8U);
    data[1] = (uint8)(value & 0xFFU);
}

static uint16 Dds_ReadBe16(const uint8 *data)
{
    return (uint16)(((uint16)data[0] << 8U) | (uint16)data[1]);
}

static Std_ReturnType Dds_RtpsTransmitFrame(const uint8 *Frame, uint16 Len)
{
    TcpIp_SockAddrType dest;
    Std_ReturnType ret = E_OK;

    if ((Frame == NULL_PTR) || (Len == 0U) || (Len > DDS_RTPS_MAX_FRAME)) {
        return E_NOT_OK;
    }
    (void)memcpy(Dds_LastRtpsFrame, Frame, (size_t)Len);
    Dds_LastRtpsFrameLength = Len;
    if ((Dds_RtpsSock != TCPIP_INVALID_SOCKET) &&
        (TcpIp_IsInitialized() != FALSE)) {
        dest.addr = DDS_RTPS_DEFAULT_MULTICAST;
        dest.port = DDS_RTPS_DISCOVERY_PORT;
        ret = TcpIp_SendTo(Dds_RtpsSock, Frame, Len, &dest);
    }
    return ret;
}

static void Dds_WriteBe32(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value >> 24U);
    data[1] = (uint8)((value >> 16U) & 0xFFU);
    data[2] = (uint8)((value >> 8U) & 0xFFU);
    data[3] = (uint8)(value & 0xFFU);
}

void Dds_Init(void)
{
    uint8 i;
    Dds_QosType def;

    Dds_DefaultQos(&def);
    for (i = 0U; i < DDS_MAX_TOPICS; ++i) {
        uint8 j;
        for (j = 0U; j < 24U; ++j) {
            Dds_Topics[i].Name[j] = 0;
        }
        Dds_Topics[i].Qos = def;
        Dds_Topics[i].Length = 0U;
        Dds_Topics[i].Sequence = 0UL;
        Dds_Topics[i].IdleCycles = 0UL;
        Dds_Topics[i].Pending = FALSE;
    }
    for (i = 0U; i < DDS_MAX_SUBSCRIBERS; ++i) {
        Dds_Subscribers[i].TopicId = 0U;
        Dds_Subscribers[i].Callback = NULL_PTR;
        Dds_Subscribers[i].Active = FALSE;
    }
    for (i = 0U; i < DDS_MAX_WRITERS; ++i) {
        Dds_Writers[i].Used = FALSE;
        Dds_Writers[i].TopicId = 0U;
        Dds_Writers[i].Qos = def;
        Dds_Writers[i].Head = 0U;
        Dds_Writers[i].Tail = 0U;
        Dds_Writers[i].Count = 0U;
    }
    for (i = 0U; i < DDS_MAX_READERS; ++i) {
        Dds_Readers[i].Used = FALSE;
        Dds_Readers[i].TopicId = 0U;
        Dds_Readers[i].Qos = def;
        Dds_Readers[i].Head = 0U;
        Dds_Readers[i].Tail = 0U;
        Dds_Readers[i].Count = 0U;
        Dds_Readers[i].DeadlineReported = FALSE;
    }
    Dds_Statistics.PublishedSamples = 0UL;
    Dds_Statistics.DeliveredSamples = 0UL;
    Dds_Statistics.DroppedSamples = 0UL;
    Dds_Statistics.DeadlineMissed = 0UL;
    Dds_Statistics.RtpsFrames = 0UL;
    Dds_Statistics.RtpsRxFrames = 0UL;
    Dds_LastRtpsFrameLength = 0U;
    Dds_Statistics.DiscoveryAnnouncements = 0UL;
    Dds_Statistics.RemoteParticipants = 0UL;
    Dds_Statistics.MatchedWriters = 0UL;
    Dds_Statistics.MatchedReaders = 0UL;
    Dds_Statistics.HeartbeatsSent = 0UL;
    Dds_Statistics.HeartbeatsReceived = 0UL;
    Dds_Statistics.AckNacksSent = 0UL;
    Dds_Statistics.AckNacksReceived = 0UL;
    Dds_Statistics.Retransmissions = 0UL;
    for (i = 0U; i < DDS_MAX_REMOTE_PARTICIPANTS; ++i) {
        Dds_RemoteParticipants[i].Valid = FALSE;
        Dds_RemoteParticipants[i].AgeCycles = 0UL;
    }
    for (i = 0U; i < DDS_MAX_REMOTE_ENDPOINTS; ++i) {
        Dds_RemoteEndpoints[i].Valid = FALSE;
    }
    for (i = 0U; i < 12U; ++i) {
        Dds_LocalPrefix[i] = (uint8)(0x10U + i);
    }
    Dds_LocalPrefix[11] = 0x01U;
    Dds_LocalAddr = TCPIP_LOCAL_IP;
    Dds_LocalPort = DDS_RTPS_DISCOVERY_PORT;
    Dds_RtpsSock = TCPIP_INVALID_SOCKET;
    Dds_LocalSockPort = 0U;
    Dds_RtpsConfigured = FALSE;
    Dds_RtpsEnabled = FALSE;
    Dds_AnnounceTimer = 0UL;
    Dds_LastRtpsFrameLength = 0U;
    Dds_Initialized = TRUE;
}

/**
 * @brief  样本进入主题并分发到所有 DataReader 历史队列。
 */
static Std_ReturnType Dds_DeliverSample(uint16 topicId, const uint8 *data,
                                        uint16 len)
{
    uint8 i;
    uint16 j;
    Dds_TopicType *topic;

    if (Dds_Initialized == FALSE) {
        return E_NOT_OK;
    }
    if (topicId >= (uint16)DDS_MAX_TOPICS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (len > DDS_MAX_SAMPLE_SIZE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if ((len > 0U) && (data == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    topic = &Dds_Topics[topicId];
    for (j = 0U; j < len; ++j) {
        topic->Data[j] = data[j];
    }
    topic->Length = len;
    topic->Pending = TRUE;
    topic->Sequence++;
    topic->IdleCycles = 0UL;
    ++Dds_Statistics.PublishedSamples;

    for (i = 0U; i < DDS_MAX_READERS; ++i) {
        Dds_ReaderType *reader = &Dds_Readers[i];
        uint8 depth;
        uint16 k;
        Dds_SampleType *sample;

        if ((reader->Used == FALSE) ||
            (reader->TopicId != topicId)) {
            continue;
        }
        depth = (uint8)((reader->Qos.historyDepth == 0U)
                            ? 1U : reader->Qos.historyDepth);
        if (depth > DDS_MAX_HISTORY_DEPTH) {
            depth = DDS_MAX_HISTORY_DEPTH;
        }
        if (reader->Count >= depth) {
            if (reader->Qos.reliability == DDS_RELIABILITY_BEST_EFFORT) {
                ++Dds_Statistics.DroppedSamples;
                continue;
            }
            reader->Tail = (uint8)((reader->Tail + 1U) % depth);
            --reader->Count;
        }
        sample = &reader->History[reader->Head];
        for (k = 0U; k < len; ++k) {
            sample->Data[k] = data[k];
        }
        sample->Length = len;
        sample->Sequence = topic->Sequence;
        reader->Head = (uint8)((reader->Head + 1U) % depth);
        ++reader->Count;
        reader->DeadlineReported = FALSE;
        ++Dds_Statistics.DeliveredSamples;
    }
    return E_OK;
}

Std_ReturnType Dds_MainFunction(void)
{
    uint8 topicId;
    uint8 subscriber;
    const Dds_TopicType *sample;
    uint32 period = (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;
    uint8 i;

    if (Dds_Initialized == FALSE) {
        return E_NOT_OK;
    }
    if (period == 0UL) {
        period = 1UL;
    }

    for (topicId = 0U; topicId < DDS_MAX_TOPICS; ++topicId) {
        if (Dds_Topics[topicId].Pending == FALSE) {
            ++Dds_Topics[topicId].IdleCycles;
            continue;
        }
        sample = &Dds_Topics[topicId];
        Dds_Topics[topicId].Pending = FALSE;
        for (subscriber = 0U; subscriber < DDS_MAX_SUBSCRIBERS;
             ++subscriber) {
            if ((Dds_Subscribers[subscriber].Active == TRUE) &&
                (Dds_Subscribers[subscriber].TopicId == (uint16)topicId)) {
                Dds_Subscribers[subscriber].Callback(sample->Data,
                                                     sample->Length);
            }
        }
    }

    for (i = 0U; i < DDS_MAX_REMOTE_PARTICIPANTS; ++i) {
        if (Dds_RemoteParticipants[i].Valid != FALSE) {
            ++Dds_RemoteParticipants[i].AgeCycles;
        }
    }
    if ((Dds_RtpsConfigured != FALSE) && (Dds_RtpsEnabled != FALSE)) {
        ++Dds_AnnounceTimer;
        if (Dds_AnnounceTimer >= DDS_RTPS_ANNOUNCE_CYCLES) {
            Dds_AnnounceTimer = 0UL;
            (void)Dds_RtpsAnnounce();
        }
        if ((Dds_RtpsSock != TCPIP_INVALID_SOCKET) &&
            (TcpIp_IsInitialized() != FALSE)) {
            uint8 rxBuffer[DDS_RTPS_MAX_FRAME];
            uint16 received = 0U;
            TcpIp_SockAddrType remote;

            if ((TcpIp_ReceiveFrom(Dds_RtpsSock, rxBuffer,
                                   (uint16)sizeof(rxBuffer), &received,
                                   &remote) == E_OK) && (received > 0U)) {
                (void)Dds_RtpsRxIndication(rxBuffer, received, remote.addr,
                                           remote.port);
            }
        }
    }

    for (i = 0U; i < DDS_MAX_READERS; ++i) {
        Dds_ReaderType *reader = &Dds_Readers[i];
        uint32 deadlineCycles;
        uint32 livelinessCycles;

        if (reader->Used == FALSE) {
            continue;
        }
        if ((reader->Qos.deadlineMs > 0UL) &&
            (reader->DeadlineReported == FALSE)) {
            deadlineCycles = (reader->Qos.deadlineMs + period - 1UL) / period;
            if (deadlineCycles == 0UL) {
                deadlineCycles = 1UL;
            }
            if (Dds_Topics[reader->TopicId].IdleCycles >= deadlineCycles) {
                ++Dds_Statistics.DeadlineMissed;
                reader->DeadlineReported = TRUE;
            }
        }
        if (reader->Qos.livelinessLeaseMs > 0UL) {
            livelinessCycles =
                (reader->Qos.livelinessLeaseMs + period - 1UL) / period;
            if (livelinessCycles == 0UL) {
                livelinessCycles = 1UL;
            }
            if ((Dds_Topics[reader->TopicId].IdleCycles >=
                 livelinessCycles) && (reader->DeadlineReported == FALSE)) {
                ++Dds_Statistics.DeadlineMissed;
                reader->DeadlineReported = TRUE;
            }
        }
    }
    return E_OK;
}

Std_ReturnType Dds_Publish(uint16 topicId, const uint8 *data, uint16 len)
{
    return Dds_DeliverSample(topicId, data, len);
}

Std_ReturnType Dds_Subscribe(uint16 topicId,
                             void (*callback)(const uint8 *, uint16))
{
    uint8 i;

    if (Dds_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_INIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (topicId >= (uint16)DDS_MAX_TOPICS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_INIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (callback == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_INIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < DDS_MAX_SUBSCRIBERS; ++i) {
        if ((Dds_Subscribers[i].Active == TRUE) &&
            (Dds_Subscribers[i].TopicId == topicId) &&
            (Dds_Subscribers[i].Callback == callback)) {
            return E_OK;
        }
    }
    for (i = 0U; i < DDS_MAX_SUBSCRIBERS; ++i) {
        if (Dds_Subscribers[i].Active == FALSE) {
            Dds_Subscribers[i].TopicId = topicId;
            Dds_Subscribers[i].Callback = callback;
            Dds_Subscribers[i].Active = TRUE;
            return E_OK;
        }
    }
    return E_NOT_OK;
}

Std_ReturnType Dds_Unsubscribe(uint16 topicId,
                               void (*callback)(const uint8 *, uint16))
{
    uint8 i;

    if ((topicId >= (uint16)DDS_MAX_TOPICS) || (callback == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_DEINIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < DDS_MAX_SUBSCRIBERS; ++i) {
        if ((Dds_Subscribers[i].Active == TRUE) &&
            (Dds_Subscribers[i].TopicId == topicId) &&
            (Dds_Subscribers[i].Callback == callback)) {
            Dds_Subscribers[i].Active = FALSE;
            Dds_Subscribers[i].Callback = NULL_PTR;
            return E_OK;
        }
    }
    return E_NOT_OK;
}

Std_ReturnType Dds_RegisterTopic(uint16 topicId, const char *name,
                                 const Dds_QosType *qos)
{
    uint8 i;

    if ((Dds_Initialized == FALSE) ||
        (topicId >= (uint16)DDS_MAX_TOPICS) || (name == NULL_PTR)) {
        return E_NOT_OK;
    }
    for (i = 0U; (i < 23U) && (name[i] != '\0'); ++i) {
        Dds_Topics[topicId].Name[i] = name[i];
    }
    Dds_Topics[topicId].Name[i] = '\0';
    if (qos != NULL_PTR) {
        Dds_Topics[topicId].Qos = *qos;
    } else {
        Dds_DefaultQos(&Dds_Topics[topicId].Qos);
    }
    return E_OK;
}

Std_ReturnType Dds_CreateDataWriter(uint16 topicId, const Dds_QosType *qos,
                                    Dds_EntityIdType *writerId)
{
    uint8 i;

    if ((Dds_Initialized == FALSE) ||
        (topicId >= (uint16)DDS_MAX_TOPICS) || (writerId == NULL_PTR)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < DDS_MAX_WRITERS; ++i) {
        if (Dds_Writers[i].Used == FALSE) {
            Dds_Writers[i].Used = TRUE;
            Dds_Writers[i].TopicId = topicId;
            if (qos != NULL_PTR) {
                Dds_Writers[i].Qos = *qos;
            } else {
                Dds_DefaultQos(&Dds_Writers[i].Qos);
            }
            *writerId = (Dds_EntityIdType)i;
            return E_OK;
        }
    }
    return E_NOT_OK;
}

Std_ReturnType Dds_CreateDataReader(uint16 topicId, const Dds_QosType *qos,
                                    Dds_EntityIdType *readerId)
{
    uint8 i;

    if ((Dds_Initialized == FALSE) ||
        (topicId >= (uint16)DDS_MAX_TOPICS) || (readerId == NULL_PTR)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < DDS_MAX_READERS; ++i) {
        if (Dds_Readers[i].Used == FALSE) {
            Dds_Readers[i].Used = TRUE;
            Dds_Readers[i].TopicId = topicId;
            if (qos != NULL_PTR) {
                Dds_Readers[i].Qos = *qos;
            } else {
                Dds_DefaultQos(&Dds_Readers[i].Qos);
            }
            Dds_Readers[i].Head = 0U;
            Dds_Readers[i].Tail = 0U;
            Dds_Readers[i].Count = 0U;
            Dds_Readers[i].DeadlineReported = FALSE;
            *readerId = (Dds_EntityIdType)i;
            return E_OK;
        }
    }
    return E_NOT_OK;
}

Std_ReturnType Dds_Write(Dds_EntityIdType writerId, const uint8 *data,
                         uint16 len)
{
    Dds_WriterType *writer;
    uint8 depth;
    Dds_SampleType *sample;

    if ((Dds_Initialized == FALSE) ||
        (writerId >= (Dds_EntityIdType)DDS_MAX_WRITERS)) {
        return E_NOT_OK;
    }
    writer = &Dds_Writers[writerId];
    if (writer->Used == FALSE) {
        return E_NOT_OK;
    }
    if (Dds_DeliverSample(writer->TopicId, data, len) != E_OK) {
        return E_NOT_OK;
    }
    if ((data == NULL_PTR) || (len > DDS_MAX_SAMPLE_SIZE)) {
        return E_OK;
    }
    depth = (uint8)((writer->Qos.historyDepth == 0U)
                        ? 1U : writer->Qos.historyDepth);
    if (depth > DDS_MAX_HISTORY_DEPTH) {
        depth = DDS_MAX_HISTORY_DEPTH;
    }
    if (writer->Count >= depth) {
        writer->Tail = (uint8)((writer->Tail + 1U) % depth);
        --writer->Count;
    }
    sample = &writer->History[writer->Head];
    (void)memcpy(sample->Data, data, (size_t)len);
    sample->Length = len;
    sample->Sequence = Dds_Topics[writer->TopicId].Sequence;
    writer->Head = (uint8)((writer->Head + 1U) % depth);
    ++writer->Count;
    if ((Dds_RtpsConfigured != FALSE) && (Dds_RtpsEnabled != FALSE)) {
        uint8 frame[DDS_RTPS_MAX_FRAME];
        uint16 written = 0U;

        if (Dds_SerializeRtpsData(frame, (uint16)sizeof(frame), &written,
                                  (uint8)DDS_MAX_READERS, (uint8)writerId,
                                  sample->Sequence, data, len) == E_OK) {
            Dds_RtpsTransmitFrame(frame, written);
        }
    }
    return E_OK;
}

Std_ReturnType Dds_Take(Dds_EntityIdType readerId, uint8 *data,
                        uint16 capacity, uint16 *length, uint32 *sequence)
{
    Dds_ReaderType *reader;
    Dds_SampleType *sample;
    uint8 depth;
    uint16 i;

    if ((readerId >= (Dds_EntityIdType)DDS_MAX_READERS) ||
        (data == NULL_PTR) || (length == NULL_PTR) ||
        (sequence == NULL_PTR)) {
        return E_NOT_OK;
    }
    reader = &Dds_Readers[readerId];
    if ((reader->Used == FALSE) || (reader->Count == 0U)) {
        return E_NOT_OK;
    }
    depth = (uint8)((reader->Qos.historyDepth == 0U)
                        ? 1U : reader->Qos.historyDepth);
    if (depth > DDS_MAX_HISTORY_DEPTH) {
        depth = DDS_MAX_HISTORY_DEPTH;
    }
    sample = &reader->History[reader->Tail];
    if (sample->Length > capacity) {
        return E_NOT_OK;
    }
    for (i = 0U; i < sample->Length; ++i) {
        data[i] = sample->Data[i];
    }
    *length = sample->Length;
    *sequence = sample->Sequence;
    reader->Tail = (uint8)((reader->Tail + 1U) % depth);
    --reader->Count;
    return E_OK;
}

Std_ReturnType Dds_DeleteWriter(Dds_EntityIdType writerId)
{
    if (writerId >= (Dds_EntityIdType)DDS_MAX_WRITERS) {
        return E_NOT_OK;
    }
    Dds_Writers[writerId].Used = FALSE;
    return E_OK;
}

Std_ReturnType Dds_DeleteReader(Dds_EntityIdType readerId)
{
    if (readerId >= (Dds_EntityIdType)DDS_MAX_READERS) {
        return E_NOT_OK;
    }
    Dds_Readers[readerId].Used = FALSE;
    Dds_Readers[readerId].Count = 0U;
    return E_OK;
}

Std_ReturnType Dds_SerializeRtpsHeader(uint8 *buffer, uint16 capacity,
                                       const uint8 *guidPrefix)
{
    uint8 i;

    if ((buffer == NULL_PTR) || (guidPrefix == NULL_PTR) ||
        (capacity < 20U)) {
        return E_NOT_OK;
    }
    buffer[0] = (uint8)'R';
    buffer[1] = (uint8)'T';
    buffer[2] = (uint8)'P';
    buffer[3] = (uint8)'S';
    buffer[4] = 2U;
    buffer[5] = 3U;
    buffer[6] = 0x01U;
    buffer[7] = 0x00U;
    for (i = 0U; i < 12U; ++i) {
        buffer[8U + i] = guidPrefix[i];
    }
    return E_OK;
}

Std_ReturnType Dds_SerializeRtpsData(uint8 *buffer, uint16 capacity,
                                     uint16 *written, uint8 readerId,
                                     uint8 writerId, uint32 sequence,
                                     const uint8 *data, uint16 len)
{
    uint8 prefix[12] = { 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 1U };
    uint16 total;
    uint32 total32;
    uint16 i;

    if ((buffer == NULL_PTR) || (written == NULL_PTR) || (data == NULL_PTR)) {
        return E_NOT_OK;
    }
    total32 = 48UL + (uint32)len;
    if ((total32 > 0xFFFFUL) || ((uint32)capacity < total32)) {
        return E_NOT_OK;
    }
    total = (uint16)total32;
    if (Dds_SerializeRtpsHeader(buffer, capacity, prefix) != E_OK) {
        return E_NOT_OK;
    }
    buffer[20] = 0x15U; /* DATA submessage */
    buffer[21] = 0x00U;
    Dds_WriteBe16(&buffer[22], (uint16)(total - 24U));
    Dds_WriteBe16(&buffer[24], 0U);
    Dds_WriteBe16(&buffer[26], 16U);
    buffer[28] = 0U;
    buffer[29] = 0U;
    buffer[30] = 0U;
    buffer[31] = readerId;
    buffer[32] = 0U;
    buffer[33] = 0U;
    buffer[34] = 0U;
    buffer[35] = writerId;
    Dds_WriteBe32(&buffer[36], 0UL);
    Dds_WriteBe32(&buffer[40], sequence);
    buffer[44] = 0x00U;
    buffer[45] = 0x01U;
    buffer[46] = 0x00U;
    buffer[47] = 0x00U;
    for (i = 0U; i < len; ++i) {
        buffer[48U + i] = data[i];
    }
    *written = total;
    ++Dds_Statistics.RtpsFrames;
    return E_OK;
}

Std_ReturnType Dds_RtpsSetLocalParticipant(const uint8 *GuidPrefix,
                                           uint32 IpAddr, uint16 Port)
{
    uint8 i;

    if ((GuidPrefix == NULL_PTR) || (IpAddr == 0UL) || (Port == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < 12U; ++i) {
        Dds_LocalPrefix[i] = GuidPrefix[i];
    }
    Dds_LocalAddr = IpAddr;
    Dds_LocalPort = Port;
    if (TcpIp_IsInitialized() != FALSE) {
        if ((Dds_RtpsSock != TCPIP_INVALID_SOCKET) &&
            (Dds_LocalSockPort != Port)) {
            (void)TcpIp_CloseSocket(Dds_RtpsSock);
            Dds_RtpsSock = TCPIP_INVALID_SOCKET;
        }
        if (Dds_RtpsSock == TCPIP_INVALID_SOCKET) {
            TcpIp_SockAddrType bindAddr;

            Dds_RtpsSock = TcpIp_Socket(TCPIP_SOCK_UDP, TCPIP_AF_INET);
            if (Dds_RtpsSock != TCPIP_INVALID_SOCKET) {
                bindAddr.addr = IpAddr;
                bindAddr.port = Port;
                if (TcpIp_Bind(Dds_RtpsSock, &bindAddr) != E_OK) {
                    (void)TcpIp_CloseSocket(Dds_RtpsSock);
                    Dds_RtpsSock = TCPIP_INVALID_SOCKET;
                } else {
                    Dds_LocalSockPort = Port;
                }
            }
        }
    }
    Dds_RtpsConfigured = TRUE;
    Dds_RtpsEnabled = TRUE;
    Dds_AnnounceTimer = 0UL;
    return E_OK;
}

static Std_ReturnType Dds_RtpsSendSubmessage(uint8 SubId,
                                             const uint8 *Payload,
                                             uint16 PayloadLen)
{
    uint8 frame[DDS_RTPS_MAX_FRAME];
    uint16 total;

    if ((Payload == NULL_PTR) ||
        ((uint32)PayloadLen + DDS_RTPS_HEADER_SIZE +
         DDS_RTPS_SUBMESSAGE_HEADER > (uint32)DDS_RTPS_MAX_FRAME)) {
        return E_NOT_OK;
    }
    if (Dds_SerializeRtpsHeader(frame, (uint16)sizeof(frame),
                                Dds_LocalPrefix) != E_OK) {
        return E_NOT_OK;
    }
    frame[DDS_RTPS_HEADER_SIZE] = SubId;
    frame[DDS_RTPS_HEADER_SIZE + 1U] = 0x00U;
    Dds_WriteBe16(&frame[DDS_RTPS_HEADER_SIZE + 2U], PayloadLen);
    (void)memcpy(&frame[DDS_RTPS_HEADER_SIZE +
                        DDS_RTPS_SUBMESSAGE_HEADER],
                 Payload, (size_t)PayloadLen);
    total = (uint16)(DDS_RTPS_HEADER_SIZE + DDS_RTPS_SUBMESSAGE_HEADER +
                     PayloadLen);
    ++Dds_Statistics.RtpsFrames;
    return Dds_RtpsTransmitFrame(frame, total);
}

Std_ReturnType Dds_RtpsAnnounce(void)
{
    uint8 payload[18];
    uint8 i;
    Std_ReturnType ret;

    if ((Dds_Initialized == FALSE) || (Dds_RtpsConfigured == FALSE)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < 12U; ++i) {
        payload[i] = Dds_LocalPrefix[i];
    }
    Dds_WriteBe16(&payload[12], Dds_LocalPort);
    Dds_WriteBe32(&payload[14], Dds_LocalAddr);
    ret = Dds_RtpsSendSubmessage(DDS_RTPS_SUB_SPDP, payload, 18U);
    ++Dds_Statistics.DiscoveryAnnouncements;
    return ret;
}

Std_ReturnType Dds_RtpsAnnounceEndpoint(boolean IsWriter, uint16 TopicId,
                                        uint8 EntityId)
{
    uint8 payload[17];
    uint8 i;
    uint8 reliability = (uint8)DDS_RELIABILITY_BEST_EFFORT;

    if ((Dds_Initialized == FALSE) || (Dds_RtpsConfigured == FALSE)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < 12U; ++i) {
        payload[i] = Dds_LocalPrefix[i];
    }
    payload[12] = (IsWriter != FALSE) ? 1U : 0U;
    Dds_WriteBe16(&payload[13], TopicId);
    payload[15] = EntityId;
    if ((IsWriter != FALSE) && (EntityId < (uint8)DDS_MAX_WRITERS)) {
        reliability = (uint8)Dds_Writers[EntityId].Qos.reliability;
    } else if (EntityId < (uint8)DDS_MAX_READERS) {
        reliability = (uint8)Dds_Readers[EntityId].Qos.reliability;
    }
    payload[16] = reliability;
    ++Dds_Statistics.DiscoveryAnnouncements;
    return Dds_RtpsSendSubmessage(DDS_RTPS_SUB_SEDP, payload, 17U);
}

Std_ReturnType Dds_RtpsSendHeartbeat(uint8 WriterId, uint32 FirstSN,
                                     uint32 LastSN)
{
    uint8 payload[9];

    if ((Dds_Initialized == FALSE) || (Dds_RtpsConfigured == FALSE)) {
        return E_NOT_OK;
    }
    payload[0] = WriterId;
    Dds_WriteBe32(&payload[1], FirstSN);
    Dds_WriteBe32(&payload[5], LastSN);
    ++Dds_Statistics.HeartbeatsSent;
    return Dds_RtpsSendSubmessage(DDS_RTPS_SUB_HEARTBEAT, payload, 9U);
}

Std_ReturnType Dds_RtpsSendAckNack(uint8 ReaderId, uint8 WriterId,
                                   uint32 BaseSN, uint32 Bitmap)
{
    uint8 payload[10];

    if ((Dds_Initialized == FALSE) || (Dds_RtpsConfigured == FALSE)) {
        return E_NOT_OK;
    }
    payload[0] = ReaderId;
    payload[1] = WriterId;
    Dds_WriteBe32(&payload[2], BaseSN);
    Dds_WriteBe32(&payload[6], Bitmap);
    ++Dds_Statistics.AckNacksSent;
    return Dds_RtpsSendSubmessage(DDS_RTPS_SUB_ACKNACK, payload, 10U);
}

static uint32 Dds_ReadBe32(const uint8 *data)
{
    return ((uint32)data[0] << 24U) | ((uint32)data[1] << 16U) |
           ((uint32)data[2] << 8U) | (uint32)data[3];
}

static void Dds_RemoteUpsertParticipant(const uint8 *Payload, uint32 IpAddr,
                                        uint16 Port)
{
    uint8 i;
    uint8 slot = DDS_MAX_REMOTE_PARTICIPANTS;
    uint8 count = 0U;

    if (memcmp(Payload, Dds_LocalPrefix, 12U) == 0) {
        return;
    }
    for (i = 0U; i < DDS_MAX_REMOTE_PARTICIPANTS; ++i) {
        if ((Dds_RemoteParticipants[i].Valid != FALSE) &&
            (memcmp(Dds_RemoteParticipants[i].GuidPrefix, Payload, 12U) == 0)) {
            slot = i;
            break;
        }
        if ((Dds_RemoteParticipants[i].Valid == FALSE) &&
            (slot == DDS_MAX_REMOTE_PARTICIPANTS)) {
            slot = i;
        }
    }
    if (slot == DDS_MAX_REMOTE_PARTICIPANTS) {
        slot = 0U;
    }
    for (i = 0U; i < 12U; ++i) {
        Dds_RemoteParticipants[slot].GuidPrefix[i] = Payload[i];
    }
    Dds_RemoteParticipants[slot].Port = Dds_ReadBe16(&Payload[12]);
    Dds_RemoteParticipants[slot].IpAddr = Dds_ReadBe32(&Payload[14]);
    if ((Dds_RemoteParticipants[slot].Port == 0U) ||
        (Dds_RemoteParticipants[slot].IpAddr == 0UL)) {
        Dds_RemoteParticipants[slot].IpAddr = IpAddr;
        Dds_RemoteParticipants[slot].Port = (Port == 0U)
            ? Dds_ReadBe16(&Payload[12]) : Port;
    }
    Dds_RemoteParticipants[slot].AgeCycles = 0UL;
    Dds_RemoteParticipants[slot].Valid = TRUE;
    for (i = 0U; i < DDS_MAX_REMOTE_PARTICIPANTS; ++i) {
        if (Dds_RemoteParticipants[i].Valid != FALSE) {
            ++count;
        }
    }
    Dds_Statistics.RemoteParticipants = (uint32)count;
}

static void Dds_RemoteUpsertEndpoint(const uint8 *Payload)
{
    uint8 i;
    uint8 slot = DDS_MAX_REMOTE_ENDPOINTS;
    boolean isWriter = (Payload[12] != 0U) ? TRUE : FALSE;
    uint16 topicId = Dds_ReadBe16(&Payload[13]);
    uint8 entityId = Payload[15];

    for (i = 0U; i < DDS_MAX_REMOTE_ENDPOINTS; ++i) {
        if ((Dds_RemoteEndpoints[i].Valid != FALSE) &&
            (memcmp(Dds_RemoteEndpoints[i].GuidPrefix, Payload, 12U) == 0) &&
            (Dds_RemoteEndpoints[i].IsWriter == isWriter) &&
            (Dds_RemoteEndpoints[i].EntityId == entityId) &&
            (Dds_RemoteEndpoints[i].TopicId == topicId)) {
            Dds_RemoteEndpoints[i].Reliability = Payload[16];
            return;
        }
        if ((Dds_RemoteEndpoints[i].Valid == FALSE) &&
            (slot == DDS_MAX_REMOTE_ENDPOINTS)) {
            slot = i;
        }
    }
    if (slot >= DDS_MAX_REMOTE_ENDPOINTS) {
        slot = 0U;
    }
    for (i = 0U; i < 12U; ++i) {
        Dds_RemoteEndpoints[slot].GuidPrefix[i] = Payload[i];
    }
    Dds_RemoteEndpoints[slot].IsWriter = isWriter;
    Dds_RemoteEndpoints[slot].TopicId = topicId;
    Dds_RemoteEndpoints[slot].EntityId = entityId;
    Dds_RemoteEndpoints[slot].Reliability = Payload[16];
    Dds_RemoteEndpoints[slot].Valid = TRUE;
    if (isWriter != FALSE) {
        ++Dds_Statistics.MatchedWriters;
    } else {
        ++Dds_Statistics.MatchedReaders;
    }
}

static void Dds_PushRemoteSample(uint8 readerId, uint8 writerId,
                                 uint32 sequence, const uint8 *payload,
                                 uint16 payloadLen)
{
    uint8 i;

    if (payloadLen > DDS_MAX_SAMPLE_SIZE) {
        return;
    }
    for (i = 0U; i < DDS_MAX_READERS; ++i) {
        Dds_ReaderType *reader = &Dds_Readers[i];
        uint8 depth;
        Dds_SampleType *sample;
        boolean target = FALSE;

        if (reader->Used == FALSE) {
            continue;
        }
        if (readerId < (uint8)DDS_MAX_READERS) {
            target = (i == readerId) ? TRUE : FALSE;
        } else if ((writerId < (uint8)DDS_MAX_WRITERS) &&
                   (Dds_Writers[writerId].Used != FALSE)) {
            target = (reader->TopicId == Dds_Writers[writerId].TopicId)
                         ? TRUE : FALSE;
        } else {
            target = TRUE;
        }
        if (target == FALSE) {
            continue;
        }
        depth = (uint8)((reader->Qos.historyDepth == 0U)
                            ? 1U : reader->Qos.historyDepth);
        if (depth > DDS_MAX_HISTORY_DEPTH) {
            depth = DDS_MAX_HISTORY_DEPTH;
        }
        if (reader->Count >= depth) {
            reader->Tail = (uint8)((reader->Tail + 1U) % depth);
            --reader->Count;
        }
        sample = &reader->History[reader->Head];
        (void)memcpy(sample->Data, payload, (size_t)payloadLen);
        sample->Length = payloadLen;
        sample->Sequence = sequence;
        reader->Head = (uint8)((reader->Head + 1U) % depth);
        ++reader->Count;
        reader->DeadlineReported = FALSE;
        ++Dds_Statistics.DeliveredSamples;
    }
}

static void Dds_RetransmitFromAckNack(uint8 writerId, uint32 baseSn,
                                      uint32 bitmap)
{
    Dds_WriterType *writer;
    uint8 depth;
    uint8 i;

    if ((writerId >= (uint8)DDS_MAX_WRITERS) ||
        (Dds_Writers[writerId].Used == FALSE)) {
        return;
    }
    writer = &Dds_Writers[writerId];
    depth = (uint8)((writer->Qos.historyDepth == 0U)
                        ? 1U : writer->Qos.historyDepth);
    if (depth > DDS_MAX_HISTORY_DEPTH) {
        depth = DDS_MAX_HISTORY_DEPTH;
    }
    for (i = 0U; i < writer->Count; ++i) {
        Dds_SampleType *sample =
            &writer->History[(writer->Tail + i) % depth];
        uint32 offset;
        boolean wanted = FALSE;

        if (sample->Sequence < baseSn) {
            continue;
        }
        offset = sample->Sequence - baseSn;
        if (bitmap == 0UL) {
            wanted = TRUE;
        } else if (offset < 32UL) {
            wanted = ((bitmap & (1UL << offset)) != 0UL) ? TRUE : FALSE;
        } else {
            /* 位图范围外不重传。 */
        }
        if (wanted != FALSE) {
            uint8 frame[DDS_RTPS_MAX_FRAME];
            uint16 written = 0U;

            if (Dds_SerializeRtpsData(frame, (uint16)sizeof(frame), &written,
                                      (uint8)DDS_MAX_READERS, writerId,
                                      sample->Sequence, sample->Data,
                                      sample->Length) == E_OK) {
                (void)Dds_RtpsTransmitFrame(frame, written);
                ++Dds_Statistics.Retransmissions;
            }
        }
    }
}

Std_ReturnType Dds_RtpsRxIndication(const uint8 *Frame, uint16 Len,
                                    uint32 RemoteAddr, uint16 RemotePort)
{
    uint16 offset = DDS_RTPS_HEADER_SIZE;

    if ((Dds_Initialized == FALSE) || (Frame == NULL_PTR) ||
        (Len < (uint16)(DDS_RTPS_HEADER_SIZE + DDS_RTPS_SUBMESSAGE_HEADER))) {
        return E_NOT_OK;
    }
    if ((Frame[0] != (uint8)'R') || (Frame[1] != (uint8)'T') ||
        (Frame[2] != (uint8)'P') || (Frame[3] != (uint8)'S')) {
        return E_NOT_OK;
    }
    ++Dds_Statistics.RtpsRxFrames;
    while ((uint16)(offset + DDS_RTPS_SUBMESSAGE_HEADER) <= Len) {
        uint8 subId = Frame[offset];
        uint16 octets = Dds_ReadBe16(&Frame[offset + 2U]);
        const uint8 *payload = &Frame[offset + DDS_RTPS_SUBMESSAGE_HEADER];

        if ((octets == 0U) ||
            ((uint32)offset + 4UL + (uint32)octets > (uint32)Len)) {
            break;
        }
        if (subId == DDS_RTPS_SUB_SPDP) {
            if (octets >= 18U) {
                Dds_RemoteUpsertParticipant(payload, RemoteAddr,
                                            RemotePort);
            }
        } else if (subId == DDS_RTPS_SUB_SEDP) {
            if (octets >= 17U) {
                Dds_RemoteUpsertEndpoint(payload);
            }
        } else if (subId == DDS_RTPS_SUB_HEARTBEAT) {
            if (octets >= 9U) {
                uint8 writerId = payload[0];
                uint32 lastSn = Dds_ReadBe32(&payload[5]);

                ++Dds_Statistics.HeartbeatsReceived;
                if ((writerId < (uint8)DDS_MAX_WRITERS) &&
                    (Dds_Writers[writerId].Used != FALSE) &&
                    (Dds_Writers[writerId].Qos.reliability ==
                     DDS_RELIABILITY_RELIABLE) && (lastSn != 0UL)) {
                    (void)Dds_RtpsSendAckNack((uint8)DDS_MAX_READERS,
                                              writerId, lastSn + 1UL, 0UL);
                }
            }
        } else if (subId == DDS_RTPS_SUB_ACKNACK) {
            if (octets >= 10U) {
                uint8 writerId = payload[1];
                uint32 baseSn = Dds_ReadBe32(&payload[2]);
                uint32 bitmap = Dds_ReadBe32(&payload[6]);

                ++Dds_Statistics.AckNacksReceived;
                Dds_RetransmitFromAckNack(writerId, baseSn, bitmap);
            }
        } else if (subId == DDS_RTPS_SUB_DATA) {
            if (octets >= 28U) {
                uint8 readerId = Frame[offset + 11U];
                uint8 writerId = Frame[offset + 15U];
                uint32 sequence = Dds_ReadBe32(&Frame[offset + 20U]);
                uint16 payloadLen = (uint16)(octets - 24U);

                if (payloadLen <= DDS_MAX_SAMPLE_SIZE) {
                    Dds_PushRemoteSample(readerId, writerId, sequence,
                                         &payload[24], payloadLen);
                }
            }
        } else {
            /* 未知子报文跳过。 */
        }
        offset = (uint16)(offset + DDS_RTPS_SUBMESSAGE_HEADER + octets);
    }
    return E_OK;
}

Std_ReturnType Dds_GetLastRtpsFrame(uint8 *Buffer, uint16 Capacity,
                                    uint16 *Length)
{
    if ((Buffer == NULL_PTR) || (Length == NULL_PTR)) {
        return E_NOT_OK;
    }
    if ((Dds_LastRtpsFrameLength == 0U) ||
        (Dds_LastRtpsFrameLength > Capacity)) {
        return E_NOT_OK;
    }
    (void)memcpy(Buffer, Dds_LastRtpsFrame,
                 (size_t)Dds_LastRtpsFrameLength);
    *Length = Dds_LastRtpsFrameLength;
    return E_OK;
}

Std_ReturnType Dds_GetRemoteParticipant(uint8 Index,
                                        Dds_RtpsParticipantType *Participant)
{
    if ((Index >= DDS_MAX_REMOTE_PARTICIPANTS) || (Participant == NULL_PTR)) {
        return E_NOT_OK;
    }
    *Participant = Dds_RemoteParticipants[Index];
    return (Participant->Valid != FALSE) ? E_OK : E_NOT_OK;
}

Std_ReturnType Dds_GetStatistics(Dds_StatisticsType *stats)
{
    if (stats == NULL_PTR) {
        return E_NOT_OK;
    }
    *stats = Dds_Statistics;
    return E_OK;
}

void Dds_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_DDS;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
