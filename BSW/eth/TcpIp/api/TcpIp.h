/**
 * @file    TcpIp.h
 * @brief   SmartCarOs TCP/IP 协议栈（Socket 抽象）。
 *
 * 轻量静态 IPv4/ARP/UDP/ICMP/TCP 协议实现：零动态内存，支持旧版
 * OpenSocket/Send/Receive 回环接口与 AUTOSAR 风格 Socket/Bind/SendTo/Connect。
 */

#ifndef TCPIP_H
#define TCPIP_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 套接字数量。 */
#define TCPIP_NUM_SOCKETS           ((uint8)BSW_CFG_TCPIP_MAX_SOCKET)
/** @brief 每个方向队列深度。 */
#define TCPIP_SOCKET_QUEUE_DEPTH    ((uint8)8U)
/** @brief 单个报文最大长度（TCP 分段/旧接口单段上限）。 */
#define TCPIP_SOCKET_BUFFER_SIZE    ((uint16)256U)
/** @brief 套接字标识。 */
typedef uint16 TcpIp_SockIdType;

/** @brief 无效套接字号。 */
#define TCPIP_INVALID_SOCKET        ((uint16)0xFFFFU)
/** @brief IPv4 MTU。 */
#define TCPIP_MTU                   ((uint16)1500U)
/** @brief ARP 缓存大小与老化周期。 */
#define TCPIP_ARP_CACHE_SIZE        ((uint8)8U)
#define TCPIP_ARP_AGING_CYCLES      ((uint16)600U)
#define TCPIP_ARP_PENDING_COUNT     ((uint8)4U)
/** @brief TCP 重传定时周期数与上限。 */
#define TCPIP_TCP_RETRANS_CYCLES    ((uint16)50U)
#define TCPIP_TCP_MAX_RETRANS       ((uint8)5U)
#define TCPIP_TIME_WAIT_CYCLES      ((uint8)5U)

/**
 * @brief 回环开关：1 = 保留旧 OpenSocket 回环兼容；0 = 仅走真实网络。
 */
#ifndef TCPIP_LOOPBACK_ENABLE
#define TCPIP_LOOPBACK_ENABLE       1
#endif

/** @brief 默认本机 IPv4 配置（网络字节序数值）。 */
#define TCPIP_IPV4(a, b, c, d) \
    ((((uint32)(a)) << 24U) | (((uint32)(b)) << 16U) | \
     (((uint32)(c)) << 8U) | ((uint32)(d)))
#define TCPIP_LOCAL_IP              TCPIP_IPV4(192U, 168U, 1U, 10U)
#define TCPIP_LOCAL_NETMASK         TCPIP_IPV4(255U, 255U, 255U, 0U)
#define TCPIP_GATEWAY_IP            TCPIP_IPV4(192U, 168U, 1U, 1U)
#define TCPIP_BROADCAST_IP          TCPIP_IPV4(255U, 255U, 255U, 255U)

/** @brief 传输层协议（IANA 协议号）。 */
typedef uint8 TcpIp_ProtocolType;
#define TCPIP_PROTOCOL_TCP          ((TcpIp_ProtocolType)6U)
#define TCPIP_PROTOCOL_UDP          ((TcpIp_ProtocolType)17U)

/** @brief AUTOSAR 套接字类型。 */
typedef uint8 TcpIp_SockType;
#define TCPIP_SOCK_UDP              ((TcpIp_SockType)0U)
#define TCPIP_SOCK_TCP              ((TcpIp_SockType)1U)
#define TCPIP_SOCK_RAW              ((TcpIp_SockType)2U)

/** @brief 地址域。 */
typedef uint8 TcpIp_DomainType;
#define TCPIP_AF_INET               ((TcpIp_DomainType)0U)
#define TCPIP_AF_INET6              ((TcpIp_DomainType)1U)

/** @brief 套接字地址（IPv4 网络字节序数值 + 主机序端口；IPv6 使用 addr6）。 */
typedef struct TcpIp_SockAddrType_tag {
    uint32 addr;
    uint16 port;
    uint8  addr6[16];
} TcpIp_SockAddrType;

/** @brief IPv6 地址长度。 */
#define TCPIP_IPV6_ADDR_LEN         ((uint8)16U)
/** @brief IPv6 默认本机地址 fd00::10。 */
#define TCPIP_LOCAL_IPV6_DEFAULT \
    { 0xFDU, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0x10U }

/** @brief 套接字状态。 */
typedef uint8 TcpIp_SocketStateType;
#define TCPIP_SOCKET_STATE_CLOSED       ((TcpIp_SocketStateType)0U)
#define TCPIP_SOCKET_STATE_OPEN         ((TcpIp_SocketStateType)1U)
#define TCPIP_SOCKET_STATE_BOUND        ((TcpIp_SocketStateType)2U)
#define TCPIP_SOCKET_STATE_LISTEN       ((TcpIp_SocketStateType)3U)
#define TCPIP_SOCKET_STATE_SYN_SENT     ((TcpIp_SocketStateType)4U)
#define TCPIP_SOCKET_STATE_SYN_RECEIVED ((TcpIp_SocketStateType)5U)
#define TCPIP_SOCKET_STATE_ESTABLISHED  ((TcpIp_SocketStateType)6U)
#define TCPIP_SOCKET_STATE_FIN_WAIT_1   ((TcpIp_SocketStateType)7U)
#define TCPIP_SOCKET_STATE_FIN_WAIT_2   ((TcpIp_SocketStateType)8U)
#define TCPIP_SOCKET_STATE_CLOSE_WAIT   ((TcpIp_SocketStateType)9U)
#define TCPIP_SOCKET_STATE_CLOSING      ((TcpIp_SocketStateType)10U)
#define TCPIP_SOCKET_STATE_LAST_ACK     ((TcpIp_SocketStateType)11U)
#define TCPIP_SOCKET_STATE_TIME_WAIT    ((TcpIp_SocketStateType)12U)

/** @brief 套接字事件。 */
typedef uint8 TcpIp_SocketEventType;
#define TCPIP_EVENT_CONNECTED           ((TcpIp_SocketEventType)1U)
#define TCPIP_EVENT_CLOSED              ((TcpIp_SocketEventType)2U)
#define TCPIP_EVENT_RX                  ((TcpIp_SocketEventType)3U)
#define TCPIP_EVENT_ERROR               ((TcpIp_SocketEventType)4U)

/** @brief 套接字事件回调原型。 */
typedef void (*TcpIp_SocketCallbackType)(TcpIp_SockIdType sockId,
                                         TcpIp_SocketEventType event);

/** @brief 协议栈统计。 */
typedef struct TcpIp_StatisticsType_tag {
    uint32 ArpRequests;
    uint32 ArpReplies;
    uint32 ArpMisses;
    uint32 IpRx;
    uint32 IpDropped;
    uint32 UdpTx;
    uint32 UdpRx;
    uint32 TcpTx;
    uint32 TcpRx;
    uint32 TcpRetrans;
    uint32 IcmpEcho;
    uint32 TcpAccepted;
    uint32 TcpRejected;
    uint32 Ipv6Rx;
    uint32 NdpSent;
    uint32 NdpReceived;
    uint32 Icmpv6Echo;
} TcpIp_StatisticsType;

/** @brief 初始化 TCP/IP 栈。 */
void TcpIp_Init(void);
/** @brief 反初始化 TCP/IP 栈。 */
void TcpIp_DeInit(void);
/** @brief 周期主函数：推进发送、重传、ARP 老化与超时。 */
void TcpIp_MainFunction(void);

/** @brief 旧接口：打开回环套接字。 */
Std_ReturnType TcpIp_OpenSocket(uint16 *sockId, uint8 protocol, uint16 port);
/** @brief 关闭套接字（兼容旧接口与新套接字）。 */
Std_ReturnType TcpIp_CloseSocket(uint16 sockId);
/** @brief 发送数据（旧接口/新 TCP 套接字）。 */
Std_ReturnType TcpIp_Send(uint16 sockId, const uint8 *data, uint16 len);
/** @brief 接收数据（不返回远端地址）。 */
Std_ReturnType TcpIp_Receive(uint16 sockId, uint8 *data, uint16 capacity,
                             uint16 *received);
/** @brief 接收数据并返回远端地址（UDP 支持）。 */
Std_ReturnType TcpIp_ReceiveFrom(TcpIp_SockIdType sockId, uint8 *data,
                                 uint16 capacity, uint16 *received,
                                 TcpIp_SockAddrType *pRemoteAddr);

/** @brief AUTOSAR 风格创建套接字。 */
TcpIp_SockIdType TcpIp_Socket(TcpIp_SockType type, uint8 domain);
/** @brief 绑定本地地址/端口。 */
Std_ReturnType TcpIp_Bind(TcpIp_SockIdType sockId,
                          const TcpIp_SockAddrType *pAddr);
/** @brief UDP 发送到目标地址。 */
Std_ReturnType TcpIp_SendTo(TcpIp_SockIdType sockId, const uint8 *pData,
                            uint16 len,
                            const TcpIp_SockAddrType *pDestAddr);
/** @brief TCP 主动连接。 */
Std_ReturnType TcpIp_Connect(TcpIp_SockIdType sockId,
                             const TcpIp_SockAddrType *pServerAddr);
/** @brief TCP 服务端监听。 */
Std_ReturnType TcpIp_TcpListen(TcpIp_SockIdType sockId);
/** @brief 带 backlog 的 TCP 监听。 */
Std_ReturnType TcpIp_TcpListenEx(TcpIp_SockIdType sockId, uint8 backlog);
/**
 * @brief 取出一个已完成三次握手的服务端连接。
 * @return E_OK 表示返回新连接套接字，E_NOT_OK 表示无待接受连接。
 */
Std_ReturnType TcpIp_TcpAccept(TcpIp_SockIdType listenSockId,
                               TcpIp_SockIdType *clientSockId,
                               TcpIp_SockAddrType *pRemoteAddr);
/** @brief 查询监听套接字当前待 accept 连接数。 */
Std_ReturnType TcpIp_GetPendingConnections(TcpIp_SockIdType listenSockId,
                                           uint8 *count);
/** @brief TCP 发送（可分段）。 */
Std_ReturnType TcpIp_TcpTransmit(TcpIp_SockIdType sockId, const uint8 *pData,
                                 uint16 len);
/** @brief TCP 主动关闭（发送 FIN）。 */
Std_ReturnType TcpIp_TcpClose(TcpIp_SockIdType sockId);
/** @brief 读取套接字状态。 */
Std_ReturnType TcpIp_GetSocketState(TcpIp_SockIdType sockId, uint8 *state);
/** @brief 注册套接字事件回调（NULL 注销）。 */
Std_ReturnType TcpIp_RegisterSocketCallback(TcpIp_SockIdType sockId,
                                            TcpIp_SocketCallbackType callback);

/** @brief 接收来自 EthIf 的 IPv4/ARP 负载（PduId 为 EthIf PDU 号）。 */
void TcpIp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/** @brief 添加静态 ARP 表项。 */
Std_ReturnType TcpIp_AddStaticArpEntry(uint32 ipAddr, const uint8 *macAddr);
/** @brief 配置/读取本机 IPv4 参数。 */
Std_ReturnType TcpIp_SetLocalIpConfig(uint32 localIp, uint32 netmask,
                                      uint32 gatewayIp);
Std_ReturnType TcpIp_GetLocalIpConfig(uint32 *localIp, uint32 *netmask,
                                      uint32 *gatewayIp);
/** @brief 配置/读取本机 IPv6 参数与静态 NDP 表项。 */
Std_ReturnType TcpIp_SetLocalIpv6Config(const uint8 *localIp6, uint8 prefixLen);
Std_ReturnType TcpIp_GetLocalIpv6Config(uint8 *localIp6, uint8 *prefixLen);
Std_ReturnType TcpIp_AddStaticNdpEntry(const uint8 *ip6, const uint8 *macAddr);

/** @brief 读取/清零统计。 */
Std_ReturnType TcpIp_GetStatistics(TcpIp_StatisticsType *stats);
Std_ReturnType TcpIp_ResetStatistics(void);
/** @brief 查询协议栈是否已初始化。 */
boolean TcpIp_IsInitialized(void);

/** @brief HAL：旧接口回环关闭时把数据发到网络（弱符号）。 */
Std_ReturnType TcpIp_Hal_Transmit(uint16 sockId, const uint8 *data, uint16 len);

/** @brief 读取版本信息。 */
void TcpIp_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* TCPIP_H */
