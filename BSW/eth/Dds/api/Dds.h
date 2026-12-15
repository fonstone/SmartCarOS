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
} Dds_StatisticsType;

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
/** @brief 读取统计。 */
Std_ReturnType Dds_GetStatistics(Dds_StatisticsType *stats);

/** @brief 读取版本信息。 */
void Dds_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* DDS_H */
