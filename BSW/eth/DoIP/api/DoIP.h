/**
 * @file    DoIP.h
 * @brief   SmartCarOs 车载以太网诊断（Diagnostics over IP）。
 *
 * 实现 ISO 13400 风格的车辆发现与 UDS over IP：解析 8 字节 DoIP 头，
 * 处理车辆识别请求（0x0001/0x0002/0x0003）、路由激活（0x0005/0x0006）
 * 与诊断报文（0x8001/0x8002/0x8003），并把 UDS 载荷交给 Dcm。
 */

#ifndef DOIP_H
#define DOIP_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"
#include "TcpIp.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 连接数量。 */
#define DOIP_NUM_CONNECTIONS            ((uint8)BSW_CFG_DOIP_MAX_CONNECTION)
/** @brief VIN 长度。 */
#define DOIP_VIN_LENGTH                 ((uint8)17U)
/** @brief DoIP 头长度。 */
#define DOIP_HEADER_LENGTH              ((uint16)8U)
/** @brief 单帧最大长度（与套接字缓冲一致，支持 Dcm 长响应）。 */
#define DOIP_MAX_FRAME                  ((uint16)BSW_CFG_DOIP_MAX_FRAME)
/** @brief 单帧最大载荷。 */
#define DOIP_MAX_PAYLOAD                ((uint16)(DOIP_MAX_FRAME - DOIP_HEADER_LENGTH))
/** @brief 响应重试队列深度。 */
#define DOIP_QUEUE_DEPTH                ((uint8)8U)
/** @brief 每连接 TCP 流重组缓冲。 */
#define DOIP_STREAM_BUFFER_SIZE         ((uint16)(DOIP_MAX_FRAME * 2U))
/** @brief TLS 记录最大长度。 */
#define DOIP_TLS_MAX_RECORD             ((uint16)(DOIP_MAX_FRAME + 64U))
#define DOIP_TLS_CERT_MAX               ((uint8)64U)
#define DOIP_TLS_PSK_MAX                ((uint8)32U)
/** @brief TLS 连接状态。 */
#define DOIP_TLS_STATE_DISABLED         ((uint8)0U)
#define DOIP_TLS_STATE_WAIT_CLIENT_HELLO ((uint8)1U)
#define DOIP_TLS_STATE_WAIT_CLIENT_KEY  ((uint8)2U)
#define DOIP_TLS_STATE_ESTABLISHED     ((uint8)3U)
#define DOIP_TLS_STATE_FAILED          ((uint8)4U)
/** @brief DoIP 使用的 SoAd PDU（TCP / UDP）。 */
#define DOIP_PDU_ID                     ((PduIdType)3U)
#define DOIP_UDP_PDU_ID                 ((PduIdType)8U)
/** @brief Dcm 识别 DoIP 请求源的 PDU 基址（基址+连接号）。 */
#define DOIP_DCM_RX_PDU_BASE            ((PduIdType)0x40U)
/** @brief 协议版本与反码。 */
#define DOIP_PROTOCOL_VERSION           ((uint8)0x02U)
#define DOIP_INVERSE_PROTOCOL_VERSION   ((uint8)0xFDU)
/** @brief 本 ECU 逻辑地址（实体地址）。 */
#define DOIP_LOGICAL_ADDRESS_ENTITY     ((uint16)0x0E80U)
/** @brief 默认诊断仪逻辑地址。 */
#define DOIP_LOGICAL_ADDRESS_TESTER     ((uint16)0x0E00U)
/** @brief 路由激活成功响应码。 */
#define DOIP_ROUTING_ACTIVATION_SUCCESS ((uint8)0x10U)
/** @brief 连接无活动超时（主函数周期数）。 */
#define DOIP_INACTIVITY_TIMEOUT         ((uint32)3000UL)

/** @brief DoIP 载荷类型。 */
#define DOIP_PT_GENERIC_NACK                    ((uint16)0x0000U)
#define DOIP_PT_VEHICLE_ID_REQUEST              ((uint16)0x0001U)
#define DOIP_PT_VEHICLE_ID_REQUEST_EID          ((uint16)0x0002U)
#define DOIP_PT_VEHICLE_ID_REQUEST_VIN          ((uint16)0x0003U)
#define DOIP_PT_VEHICLE_ANNOUNCEMENT            ((uint16)0x0004U)
#define DOIP_PT_ROUTING_ACTIVATION_REQUEST      ((uint16)0x0005U)
#define DOIP_PT_ROUTING_ACTIVATION_RESPONSE     ((uint16)0x0006U)
#define DOIP_PT_ALIVE_CHECK_REQUEST             ((uint16)0x0007U)
#define DOIP_PT_ALIVE_CHECK_RESPONSE            ((uint16)0x0008U)
#define DOIP_PT_ENTITY_STATUS_REQUEST           ((uint16)0x4001U)
#define DOIP_PT_ENTITY_STATUS_RESPONSE          ((uint16)0x4002U)
#define DOIP_PT_POWER_MODE_INFO_REQUEST         ((uint16)0x4003U)
#define DOIP_PT_POWER_MODE_INFO_RESPONSE        ((uint16)0x4004U)
#define DOIP_PT_DIAGNOSTIC_MESSAGE              ((uint16)0x8001U)
#define DOIP_PT_DIAGNOSTIC_ACK                  ((uint16)0x8002U)
#define DOIP_PT_DIAGNOSTIC_NACK                 ((uint16)0x8003U)

/** @brief 路由激活响应码。 */
#define DOIP_RA_UNKNOWN_SOURCE                  ((uint8)0x00U)
#define DOIP_RA_UNSUPPORTED_TLS                 ((uint8)0x02U)
#define DOIP_RA_TLS_REQUIRED                    ((uint8)0x03U)
#define DOIP_RA_AUTH_REQUIRED                   ((uint8)0x04U)
#define DOIP_RA_UNSUPPORTED_ACTIVATION_TYPE     ((uint8)0x06U)
#define DOIP_RA_SUCCESS                         ((uint8)0x10U)

/** @brief 电源模式。 */
#define DOIP_POWER_MODE_NOT_READY               ((uint8)0x00U)
#define DOIP_POWER_MODE_READY                   ((uint8)0x01U)

/** @brief 诊断否定应答码。 */
#define DOIP_DIAG_NACK_INVALID_SOURCE           ((uint8)0x00U)
#define DOIP_DIAG_NACK_UNKNOWN_TARGET           ((uint8)0x01U)
#define DOIP_DIAG_NACK_TOO_LARGE                ((uint8)0x02U)
#define DOIP_DIAG_NACK_OUT_OF_MEMORY            ((uint8)0x03U)
#define DOIP_DIAG_NACK_TARGET_UNREACHABLE       ((uint8)0x04U)

/** @brief 连接状态。 */
typedef uint8 DoIP_ConnectionStateType;
#define DOIP_CONNECTION_STATE_CLOSED        ((DoIP_ConnectionStateType)0U)
#define DOIP_CONNECTION_STATE_ACTIVE        ((DoIP_ConnectionStateType)1U)

/** @brief DoIP 统计。 */
typedef struct DoIP_StatisticsType_tag {
    uint32 RxFrames;
    uint32 TxFrames;
    uint32 VehicleIdentifications;
    uint32 RoutingActivations;
    uint32 DiagnosticMessages;
    uint32 Acks;
    uint32 Nacks;
    uint32 AliveChecks;
    uint32 Timeouts;
    uint32 StreamFrames;
    uint32 StreamDropped;
    uint32 TlsHandshakes;
    uint32 TlsFailures;
    uint32 TlsRecordsEncrypted;
    uint32 TlsRecordsDecrypted;
} DoIP_StatisticsType;

/** @brief DoIP TLS 运行配置（静态证书与 PSK）。 */
typedef struct DoIP_TlsProfileType_tag {
    uint8   ServerCert[DOIP_TLS_CERT_MAX];
    uint8   ServerCertLen;
    uint8   ClientCert[DOIP_TLS_CERT_MAX];
    uint8   ClientCertLen;
    uint8   Psk[DOIP_TLS_PSK_MAX];
    uint8   PskLen;
    boolean RequireClientCert;
} DoIP_TlsProfileType;

/**
 * @brief  初始化 DoIP（同时初始化 SoAd/TcpIp）。
 */
void DoIP_Init(void);

/**
 * @brief  周期主函数：连接超时处理与响应重试。
 */
void DoIP_MainFunction(void);

/**
 * @brief  发送诊断响应。
 * @param  TxPduId    目标连接号（>=DOIP_NUM_CONNECTIONS 时取首个活动连接）。
 * @param  PduInfoPtr UDS 响应数据。
 * @return E_OK 表示已发送或已入重试队列。
 */
Std_ReturnType DoIP_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  接收一帧 DoIP 报文。
 * @param  RxPduId    连接号。
 * @param  PduInfoPtr 完整 DoIP 报文。
 */
void DoIP_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/** @brief 规范兼容入口：UDP 接收回调。 */
void DoIP_UdpRxIndication(const uint8 *pData, uint16 len,
                          const TcpIp_SockAddrType *pRemoteAddr);
/** @brief 规范兼容入口：TCP 接收回调。 */
void DoIP_TcpRxIndication(uint8 SockId, const uint8 *pData, uint16 len);
/** @brief 规范兼容入口：TCP 连接状态回调。 */
void DoIP_TcpConnState(uint8 SockId, boolean Connected);
/** @brief 规范兼容入口：发送诊断响应。 */
Std_ReturnType DoIP_SendDiagResp(PduIdType TxPduId,
                                 const PduInfoType *PduInfoPtr);
/** @brief 设置/读取 DoIP 电源模式。 */
Std_ReturnType DoIP_SetPowerMode(uint8 mode);
Std_ReturnType DoIP_GetPowerMode(uint8 *mode);

/**
 * @brief  读取车辆公告信息。
 * @param  vin            输出 VIN（至少 DOIP_VIN_LENGTH 字节）。
 * @param  logicalAddress 输出本 ECU 逻辑地址。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType DoIP_GetVehicleAnnouncement(uint8 *vin, uint16 *logicalAddress);

/**
 * @brief  读取连接状态。
 * @param  connection 连接号。
 * @param  state      输出状态。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType DoIP_GetConnectionState(uint8 connection,
                                       DoIP_ConnectionStateType *state);

/**
 * @brief  通过 UDP 广播发送车辆公告（0x0004）。
 */
Std_ReturnType DoIP_SendVehicleAnnouncement(void);

/**
 * @brief  设置连接无活动超时的主函数周期数。
 */
Std_ReturnType DoIP_SetInactivityTimeout(uint32 cycles);

/**
 * @brief  可选 TLS 门控（BSW_CFG_DOIP_TLS_ENABLE 未开启时需先加载运行配置）。
 */
Std_ReturnType DoIP_EnableTls(boolean enable);
Std_ReturnType DoIP_GetTlsEnabled(boolean *enabled);
/** @brief 配置 TLS 静态证书与 PSK（长度受限，PSK 至少 16 字节）。 */
Std_ReturnType DoIP_TlsSetProfile(const DoIP_TlsProfileType *Profile);
/** @brief 清除 TLS 运行配置。 */
void DoIP_TlsClearProfile(void);
/** @brief 读取连接 TLS 状态（DOIP_TLS_STATE_*）。 */
Std_ReturnType DoIP_TlsGetState(uint8 Connection, uint8 *State);
/** @brief 构造客户端握手记录（ClientHello / ClientKeyExchange）供诊断仪/测试使用。 */
Std_ReturnType DoIP_TlsBuildClientHello(uint8 *Buffer, uint16 Capacity,
                                        uint16 *Length,
                                        const uint8 *ClientRandom,
                                        const uint8 *ClientCert,
                                        uint8 ClientCertLen);
Std_ReturnType DoIP_TlsBuildClientKeyExchange(uint8 *Buffer, uint16 Capacity,
                                              uint16 *Length,
                                              const uint8 *ClientRandom,
                                              const uint8 *ServerRandom,
                                              const uint8 *Psk,
                                              uint8 PskLen);
/** @brief 使用已建立连接的会话密钥构造应用数据记录（测试/诊断仪侧加密）。 */
Std_ReturnType DoIP_TlsBuildApplicationRecord(uint8 Connection,
                                              uint32 Sequence,
                                              const uint8 *Plain,
                                              uint16 PlainLen,
                                              uint8 *Record,
                                              uint16 Capacity,
                                              uint16 *RecordLen);
/** @brief 读取最近一次握手/发送的 TLS 原始记录（追踪/互操作测试）。 */
Std_ReturnType DoIP_TlsGetLastHandshake(uint8 *Buffer, uint16 Capacity,
                                        uint16 *Length);
Std_ReturnType DoIP_TlsGetLastTxRecord(uint8 *Buffer, uint16 Capacity,
                                       uint16 *Length);

/**
 * @brief  读取统计信息。
 */
Std_ReturnType DoIP_GetStatistics(DoIP_StatisticsType *stats);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void DoIP_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* DOIP_H */
