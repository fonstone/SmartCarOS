/**
 * @file    Dds.h
 * @brief   SmartCarOs DDS 发布/订阅（Data Distribution Service）。
 *
 * 静态主题/DataWriter/DataReader 实体、QoS（可靠性/历史深度/Deadline/存活租约）、
 * 历史样本缓存与 RTPS 头/DATA 子报文字节序列化，兼容既有 Publish/Subscribe API。
 */

#ifndef DDS_H
#define DDS_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 主题数量。 */
#define DDS_MAX_TOPICS              ((uint8)8U)
/** @brief 回调订阅者数量。 */
#define DDS_MAX_SUBSCRIBERS         ((uint8)8U)
/** @brief 单样本最大长度。 */
#define DDS_MAX_SAMPLE_SIZE         ((uint16)64U)
/** @brief DataWriter/DataReader 数量。 */
#define DDS_MAX_WRITERS             ((uint8)8U)
#define DDS_MAX_READERS             ((uint8)8U)
/** @brief 单 Reader 历史队列最大深度。 */
#define DDS_MAX_HISTORY_DEPTH       ((uint8)8U)

/** @brief QoS：可靠性。 */
typedef uint8 Dds_ReliabilityQosType;
#define DDS_RELIABILITY_BEST_EFFORT ((Dds_ReliabilityQosType)0U)
#define DDS_RELIABILITY_RELIABLE    ((Dds_ReliabilityQosType)1U)

/** @brief QoS 策略集合。 */
typedef struct Dds_QosType_tag {
    Dds_ReliabilityQosType reliability;
    uint16 historyDepth;
    uint32 deadlineMs;
    uint32 livelinessLeaseMs;
    boolean durable;
} Dds_QosType;

/** @brief 实体标识（同类型内索引）。 */
typedef uint16 Dds_EntityIdType;

/** @brief 统计信息。 */
typedef struct Dds_StatisticsType_tag {
    uint32 PublishedSamples;
    uint32 DeliveredSamples;
    uint32 DroppedSamples;
    uint32 DeadlineMissed;
    uint32 RtpsFrames;
    uint32 RtpsRxFrames;
    uint32 DiscoveryAnnouncements;
    uint32 RemoteParticipants;
    uint32 MatchedWriters;
    uint32 MatchedReaders;
    uint32 HeartbeatsSent;
    uint32 HeartbeatsReceived;
    uint32 AckNacksSent;
    uint32 AckNacksReceived;
    uint32 Retransmissions;
} Dds_StatisticsType;

/** @brief 远端 RTPS 参与者信息。 */
typedef struct Dds_RtpsParticipantType_tag {
    uint8  GuidPrefix[12];
    uint32 IpAddr;
    uint16 Port;
    uint32 AgeCycles;
    boolean Valid;
} Dds_RtpsParticipantType;

/** @brief 订阅回调原型。 */
typedef void (*Dds_CallbackType)(const uint8 *data, uint16 len);

/** @brief 初始化发布/订阅模块。 */
void Dds_Init(void);

/** @brief 周期主函数：分发待回调样本并检查 Deadline/存活租约。 */
Std_ReturnType Dds_MainFunction(void);

/** @brief 发布一个样本（兼容旧接口）。 */
Std_ReturnType Dds_Publish(uint16 topicId, const uint8 *data, uint16 len);

/** @brief 订阅主题（兼容旧回调接口）。 */
Std_ReturnType Dds_Subscribe(uint16 topicId, void (*callback)(const uint8 *, uint16));

/** @brief 取消订阅。 */
Std_ReturnType Dds_Unsubscribe(uint16 topicId, void (*callback)(const uint8 *, uint16));

/** @brief 注册/配置主题名称与 QoS。 */
Std_ReturnType Dds_RegisterTopic(uint16 topicId, const char *name,
                                 const Dds_QosType *qos);
/** @brief 创建 DataWriter。 */
Std_ReturnType Dds_CreateDataWriter(uint16 topicId, const Dds_QosType *qos,
                                    Dds_EntityIdType *writerId);
/** @brief 创建 DataReader。 */
Std_ReturnType Dds_CreateDataReader(uint16 topicId, const Dds_QosType *qos,
                                    Dds_EntityIdType *readerId);
/** @brief DataWriter 写入样本。 */
Std_ReturnType Dds_Write(Dds_EntityIdType writerId, const uint8 *data,
                         uint16 len);
/** @brief DataReader 取走一个历史样本。 */
Std_ReturnType Dds_Take(Dds_EntityIdType readerId, uint8 *data,
                        uint16 capacity, uint16 *length, uint32 *sequence);
/** @brief 销毁 DataWriter/DataReader。 */
Std_ReturnType Dds_DeleteWriter(Dds_EntityIdType writerId);
Std_ReturnType Dds_DeleteReader(Dds_EntityIdType readerId);

/** @brief 序列化 RTPS 消息头（20 字节）。 */
Std_ReturnType Dds_SerializeRtpsHeader(uint8 *buffer, uint16 capacity,
                                       const uint8 *guidPrefix);
/** @brief 序列化 RTPS DATA 子报文（含头部）。 */
Std_ReturnType Dds_SerializeRtpsData(uint8 *buffer, uint16 capacity,
                                     uint16 *written, uint8 readerId,
                                     uint8 writerId, uint32 sequence,
                                     const uint8 *data, uint16 len);

/** @brief 配置本地 RTPS 参与者（GUID 前缀、监听地址与端口），并启动发现。 */
Std_ReturnType Dds_RtpsSetLocalParticipant(const uint8 *GuidPrefix,
                                           uint32 IpAddr, uint16 Port);
/** @brief 发送 SPDP 参与者公告。 */
Std_ReturnType Dds_RtpsAnnounce(void);
/** @brief 发送 SEDP 端点公告（IsWriter=TRUE 公告本地 Writer）。 */
Std_ReturnType Dds_RtpsAnnounceEndpoint(boolean IsWriter, uint16 TopicId,
                                        uint8 EntityId);
/** @brief 发送 HEARTBEAT 子报文。 */
Std_ReturnType Dds_RtpsSendHeartbeat(uint8 WriterId, uint32 FirstSN,
                                     uint32 LastSN);
/** @brief 发送 ACKNACK 子报文。 */
Std_ReturnType Dds_RtpsSendAckNack(uint8 ReaderId, uint8 WriterId,
                                   uint32 BaseSN, uint32 Bitmap);
/** @brief RTPS 报文接收入口（SPDP/SEDP/DATA/HEARTBEAT/ACKNACK）。 */
Std_ReturnType Dds_RtpsRxIndication(const uint8 *Frame, uint16 Len,
                                    uint32 RemoteAddr, uint16 RemotePort);
/** @brief 读取最近一次发送的 RTPS 帧（用于追踪/测试）。 */
Std_ReturnType Dds_GetLastRtpsFrame(uint8 *Buffer, uint16 Capacity,
                                    uint16 *Length);
/** @brief 读取远端参与者表。 */
Std_ReturnType Dds_GetRemoteParticipant(uint8 Index,
                                        Dds_RtpsParticipantType *Participant);
/** @brief 读取统计。 */
Std_ReturnType Dds_GetStatistics(Dds_StatisticsType *stats);

/** @brief 读取版本信息。 */
void Dds_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* DDS_H */
