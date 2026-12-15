/**
 * @file    Dds.c
 * @brief   Dds 实现：主题 QoS + Writer/Reader 历史队列 + RTPS 序列化。
 */

#include "Dds.h"
#include "Det.h"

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
    boolean     Used;
    uint16      TopicId;
    Dds_QosType Qos;
} Dds_WriterType;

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
static Dds_StatisticsType Dds_Statistics;
static boolean Dds_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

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
    if (writerId >= (Dds_EntityIdType)DDS_MAX_WRITERS) {
        return E_NOT_OK;
    }
    if (Dds_Writers[writerId].Used == FALSE) {
        return E_NOT_OK;
    }
    return Dds_DeliverSample(Dds_Writers[writerId].TopicId, data, len);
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
