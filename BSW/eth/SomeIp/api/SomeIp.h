/**
 * @file    SomeIp.h
 * @brief   SmartCarOs SOME/IP 协议与 SOME/IP-SD 实现。
 *
 * 按 SOME/IP 16 字节大端头组帧/解析，支持 RPC 请求-响应匹配、方法分发、
 * 事件发布/订阅、服务发现（Offer/Find/Subscribe + Entry/Option）与序列化辅助。
 */

#ifndef SOMEIP_H
#define SOMEIP_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"
#include "TcpIp.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief SOME/IP 头长度。 */
#define SOMEIP_HEADER_LENGTH        ((uint16)16U)
/** @brief 单帧最大长度（与套接字缓冲一致）。 */
#define SOMEIP_MAX_FRAME            ((uint16)256U)
/** @brief 单帧最大载荷。 */
#define SOMEIP_MAX_PAYLOAD          ((uint16)(SOMEIP_MAX_FRAME - SOMEIP_HEADER_LENGTH))
/** @brief 协议版本。 */
#define SOMEIP_PROTOCOL_VERSION     ((uint8)0x01U)
/** @brief 接口版本（默认值）。 */
#define SOMEIP_INTERFACE_VERSION    ((uint8)0x01U)
/** @brief 本端 Client ID。 */
#define SOMEIP_CLIENT_ID            ((uint16)0x0000U)
/** @brief SOME/IP 使用的 SoAd PDU。 */
#define SOMEIP_PDU_ID               ((PduIdType)1U)
/** @brief SOME/IP-SD 使用的 SoAd PDU 与协议常量。 */
#define SOMEIP_SD_PDU_ID            ((PduIdType)0U)
#define SOMEIP_SD_SERVICE_ID        ((uint16)0xFFFFU)
#define SOMEIP_SD_METHOD_ID         ((uint16)0x8100U)
#define SOMEIP_SD_MULTICAST_ADDR    TCPIP_IPV4(224U, 244U, 224U, 245U)
#define SOMEIP_SD_PORT              ((uint16)30490U)
/** @brief 发送重试队列深度。 */
#define SOMEIP_QUEUE_DEPTH          ((uint8)8U)
/** @brief 配置与运行表规模。 */
#define SOMEIP_MAX_SERVICES         ((uint8)8U)
#define SOMEIP_MAX_METHODS          ((uint8)16U)
#define SOMEIP_MAX_EVENTS           ((uint8)16U)
#define SOMEIP_MAX_PENDING          ((uint8)8U)
#define SOMEIP_MAX_REMOTE_SERVICES  ((uint8)8U)

/** @brief 报文类型。 */
typedef uint8 SomeIp_MessageTypeType;
#define SOMEIP_MSG_REQUEST              ((SomeIp_MessageTypeType)0x00U)
#define SOMEIP_MSG_REQUEST_NO_RETURN    ((SomeIp_MessageTypeType)0x01U)
#define SOMEIP_MSG_NOTIFICATION         ((SomeIp_MessageTypeType)0x02U)
#define SOMEIP_MSG_RESPONSE             ((SomeIp_MessageTypeType)0x80U)
#define SOMEIP_MSG_ERROR                ((SomeIp_MessageTypeType)0x81U)
/** @brief SOME/IP-TP 标志位（message type bit5）。 */
#define SOMEIP_MSG_TP_FLAG              ((uint8)0x20U)
#define SOMEIP_TP_HEADER_LENGTH         ((uint16)4U)
#define SOMEIP_TP_MAX_MESSAGE           ((uint16)512U)
#define SOMEIP_TP_MAX_SEGMENT           ((uint16)64U)
#define SOMEIP_TP_SLOTS                 ((uint8)2U)

/** @brief 返回码。 */
typedef uint8 SomeIp_ReturnCodeType;
#define SOMEIP_RET_OK                   ((SomeIp_ReturnCodeType)0x00U)
#define SOMEIP_RET_NOT_OK               ((SomeIp_ReturnCodeType)0x01U)
#define SOMEIP_RET_UNKNOWN_SERVICE      ((SomeIp_ReturnCodeType)0x02U)
#define SOMEIP_RET_UNKNOWN_METHOD       ((SomeIp_ReturnCodeType)0x03U)
#define SOMEIP_RET_NOT_READY            ((SomeIp_ReturnCodeType)0x04U)
#define SOMEIP_RET_NOT_REACHABLE        ((SomeIp_ReturnCodeType)0x05U)
#define SOMEIP_RET_TIMEOUT              ((SomeIp_ReturnCodeType)0x06U)
#define SOMEIP_RET_WRONG_PROTOCOL_VER   ((SomeIp_ReturnCodeType)0x07U)
#define SOMEIP_RET_WRONG_INTERFACE_VER  ((SomeIp_ReturnCodeType)0x08U)
#define SOMEIP_RET_MALFORMED_MESSAGE    ((SomeIp_ReturnCodeType)0x09U)
#define SOMEIP_RET_WRONG_MESSAGE_TYPE   ((SomeIp_ReturnCodeType)0x0AU)

/** @brief SOME/IP 头部。 */
typedef struct SomeIp_MessageHeaderType_tag {
    uint16 serviceId;
    uint16 methodId;
    uint32 length;
    uint16 clientId;
    uint16 sessionId;
    uint8  protocolVersion;
    uint8  interfaceVersion;
    uint8  messageType;
    uint8  returnCode;
} SomeIp_MessageHeaderType;

/** @brief 服务实例配置。 */
typedef struct SomeIp_ServiceInstanceType_tag {
    uint16  serviceId;
    uint16  instanceId;
    uint8   majorVersion;
    uint8   minorVersion;
    boolean isProvider;
} SomeIp_ServiceInstanceType;

/** @brief 方法/事件配置。 */
typedef struct SomeIp_MethodConfigType_tag {
    uint16    methodId;
    uint8     msgType;
    uint16    serviceIdx;
    PduIdType txPduId;
} SomeIp_MethodConfigType;

/** @brief 服务发现配置。 */
typedef struct SomeIp_SdConfigType_tag {
    uint32 sdMulticastAddr;
    uint16 sdPort;
    uint16 offerInterval;   /* ms */
    uint32 ttl;             /* 秒 */
} SomeIp_SdConfigType;

/** @brief 统计信息。 */
typedef struct SomeIp_StatisticsType_tag {
    uint32 TxMessages;
    uint32 RxMessages;
    uint32 RequestsHandled;
    uint32 ResponsesMatched;
    uint32 NotificationsReceived;
    uint32 SdTx;
    uint32 SdRx;
    uint32 VersionErrors;
    uint32 ErrorResponses;
    uint32 Dropped;
    uint32 PendingTimeouts;
    uint32 TpSegmentsSent;
    uint32 TpSegmentsReceived;
    uint32 TpReassemblies;
    uint32 TpTimeouts;
    uint32 TpDrops;
} SomeIp_StatisticsType;

/** @brief 方法服务端处理回调。 */
typedef Std_ReturnType (*SomeIp_MethodHandlerType)(
    const SomeIp_MessageHeaderType *header,
    const uint8 *requestPayload, uint16 requestLen,
    uint8 *responsePayload, uint16 responseCapacity, uint16 *responseLen);
/** @brief 客户端响应回调。 */
typedef void (*SomeIp_ResponseHandlerType)(
    const SomeIp_MessageHeaderType *header,
    const uint8 *payload, uint16 payloadLen);
/** @brief 事件/通知接收回调。 */
typedef void (*SomeIp_NotifyHandlerType)(
    const SomeIp_MessageHeaderType *header,
    const uint8 *payload, uint16 payloadLen);

/** @brief 初始化 SOME/IP（同时初始化 SoAd/TcpIp 并注册接收回调）。 */
void SomeIp_Init(void);
/** @brief 周期主函数：重试队列、请求超时、SD 周期 Offer 与 SoAd 轮询。 */
void SomeIp_MainFunction(void);

/** @brief 发送 Request 报文（兼容接口）。 */
Std_ReturnType SomeIp_Send(uint16 serviceId, uint16 methodId,
                           const uint8 *payload, uint16 len);
/** @brief 发送指定类型 SOME/IP 报文（兼容接口）。 */
Std_ReturnType SomeIp_SendMessage(uint16 serviceId, uint16 methodId,
                                  SomeIp_MessageTypeType messageType,
                                  const uint8 *payload, uint16 len);
/** @brief 解析一帧 SOME/IP 报文（兼容接口）。 */
Std_ReturnType SomeIp_Receive(const uint8 *frame, uint16 len,
                              uint16 *serviceId, uint16 *methodId,
                              uint8 *payload, uint16 capacity,
                              uint16 *payloadLen);

/** @brief 发送 RPC 请求并登记待响应匹配表。 */
Std_ReturnType SomeIp_SendRequest(uint16 serviceId, uint16 methodId,
                                  const uint8 *pPayload, uint16 payloadLen,
                                  uint16 clientId, uint16 sessionId);
/** @brief 发送 RPC 响应。 */
Std_ReturnType SomeIp_SendResponse(uint16 serviceId, uint16 methodId,
                                   const uint8 *pPayload, uint16 payloadLen,
                                   uint16 clientId, uint16 sessionId,
                                   uint8 returnCode);
/** @brief 发送事件通知。 */
Std_ReturnType SomeIp_SendNotification(uint16 serviceId, uint16 eventId,
                                       const uint8 *pPayload,
                                       uint16 payloadLen);
/**
 * @brief  发送 SOME/IP-TP 分段报文（大载荷自动按 16 字节对齐偏移分片）。
 */
Std_ReturnType SomeIp_SendTpMessage(uint16 serviceId, uint16 methodId,
                                    SomeIp_MessageTypeType messageType,
                                    const uint8 *pPayload, uint16 payloadLen,
                                    uint16 clientId, uint16 sessionId);

/** @brief 接收来自 SoAd 的 SOME/IP 或 SOME/IP-SD 报文。 */
Std_ReturnType SomeIp_RxIndication(PduIdType RxPduId,
                                   const PduInfoType *PduInfoPtr);

/** @brief 注册/更新服务实例配置。 */
Std_ReturnType SomeIp_RegisterService(
    const SomeIp_ServiceInstanceType *service, PduIdType txPduId);
/** @brief 注册方法配置（报文类型与发送 PDU）。 */
Std_ReturnType SomeIp_RegisterMethodConfig(uint16 serviceId, uint16 methodId,
                                           uint8 msgType, PduIdType txPduId);
/** @brief 注册方法服务端处理函数。 */
Std_ReturnType SomeIp_RegisterMethodHandler(
    uint16 serviceId, uint16 methodId, SomeIp_MethodHandlerType handler);
/** @brief 注册客户端响应处理函数。 */
Std_ReturnType SomeIp_RegisterResponseHandler(
    uint16 serviceId, uint16 methodId, SomeIp_ResponseHandlerType handler);
/** @brief 注册事件/通知处理函数。 */
Std_ReturnType SomeIp_RegisterEventHandler(
    uint16 serviceId, uint16 eventId, SomeIp_NotifyHandlerType handler);

/** @brief 读取待响应请求数量。 */
Std_ReturnType SomeIp_GetPendingCount(uint8 *count);
/** @brief 读取统计。 */
Std_ReturnType SomeIp_GetStatistics(SomeIp_StatisticsType *stats);

/** @brief 服务发现：注册并发布服务。 */
Std_ReturnType SomeIpSd_OfferService(uint16 serviceId, uint16 instanceId);
/** @brief 服务发现：停止发布服务（TTL=0）。 */
Std_ReturnType SomeIpSd_StopOfferService(uint16 serviceId, uint16 instanceId);
/** @brief 服务发现：查找服务。 */
Std_ReturnType SomeIpSd_FindService(uint16 serviceId, uint16 instanceId);
/** @brief 服务发现：订阅事件组。 */
Std_ReturnType SomeIpSd_SubscribeEventgroup(uint16 serviceId,
                                            uint16 instanceId,
                                            uint16 eventgroupId);
/** @brief 查询远端服务是否可用。 */
Std_ReturnType SomeIpSd_IsServiceAvailable(uint16 serviceId,
                                           uint16 instanceId,
                                           boolean *available);

/** @brief 序列化/反序列化辅助（大端）。 */
void SomeIp_SerializeUint8(uint8 *buffer, uint8 value);
void SomeIp_SerializeUint16(uint8 *buffer, uint16 value);
void SomeIp_SerializeUint32(uint8 *buffer, uint32 value);
void SomeIp_SerializeUint64(uint8 *buffer, uint64 value);
uint8 SomeIp_DeserializeUint8(const uint8 *buffer);
uint16 SomeIp_DeserializeUint16(const uint8 *buffer);
uint32 SomeIp_DeserializeUint32(const uint8 *buffer);
uint64 SomeIp_DeserializeUint64(const uint8 *buffer);
Std_ReturnType SomeIp_SerializeString(uint8 *buffer, uint16 capacity,
                                      const char *text, uint16 *written);
Std_ReturnType SomeIp_DeserializeString(const uint8 *buffer, uint16 length,
                                        char *text, uint16 capacity,
                                        uint16 *written);

/** @brief 读取版本信息。 */
void SomeIp_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* SOMEIP_H */
