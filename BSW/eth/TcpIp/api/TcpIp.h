/**
 * @file    TcpIp.h
 * @brief   SmartCarOs TCP/IP 协议栈（Socket 抽象）。
 *
 * 管理 8 个传输层套接字（TCP/UDP），每个套接字维护 4 × 256 字节
 * 发送/接收队列。主机构建默认开启回环：主函数把待发送段搬回接收队列，
 * 便于在没有网卡的情况下验证上层协议。目标板关闭回环并实现
 * TcpIp_Hal_Transmit。
 */

#ifndef TCPIP_H
#define TCPIP_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 套接字数量。 */
#define TCPIP_NUM_SOCKETS           ((uint8)BSW_CFG_TCPIP_MAX_SOCKET)
/** @brief 每个方向队列深度。 */
#define TCPIP_SOCKET_QUEUE_DEPTH    ((uint8)4U)
/** @brief 单个报文最大长度。 */
#define TCPIP_SOCKET_BUFFER_SIZE    ((uint16)256U)
/** @brief 无效套接字号。 */
#define TCPIP_INVALID_SOCKET        ((uint16)0xFFFFU)

/**
 * @brief 回环开关：1 = 发送段回环到本套接字接收队列（主机验证）；
 *        0 = 调用 TcpIp_Hal_Transmit 交给真实网络。
 */
#ifndef TCPIP_LOOPBACK_ENABLE
#define TCPIP_LOOPBACK_ENABLE       1
#endif

/** @brief 传输层协议（IANA 协议号）。 */
typedef uint8 TcpIp_ProtocolType;
#define TCPIP_PROTOCOL_TCP          ((TcpIp_ProtocolType)6U)
#define TCPIP_PROTOCOL_UDP          ((TcpIp_ProtocolType)17U)

/** @brief 套接字状态。 */
typedef uint8 TcpIp_SocketStateType;
#define TCPIP_SOCKET_STATE_CLOSED   ((TcpIp_SocketStateType)0U)
#define TCPIP_SOCKET_STATE_OPEN     ((TcpIp_SocketStateType)1U)

/**
 * @brief  初始化 TCP/IP 栈，关闭所有套接字。
 */
void TcpIp_Init(void);

/**
 * @brief  周期主函数：推进发送队列（回环或交给 HAL）。
 */
void TcpIp_MainFunction(void);

/**
 * @brief  打开一个套接字。
 * @param  sockId   输出套接字号（0..TCPIP_NUM_SOCKETS-1）。
 * @param  protocol TCPIP_PROTOCOL_TCP 或 TCPIP_PROTOCOL_UDP。
 * @param  port     本地端口（非 0）。
 * @return E_OK 表示打开成功。
 */
Std_ReturnType TcpIp_OpenSocket(uint16 *sockId, uint8 protocol, uint16 port);

/**
 * @brief  关闭套接字并清空队列。
 * @param  sockId 套接字号。
 * @return E_OK 表示关闭成功。
 */
Std_ReturnType TcpIp_CloseSocket(uint16 sockId);

/**
 * @brief  发送一段数据（入发送队列）。
 * @param  sockId 套接字号。
 * @param  data   数据。
 * @param  len    长度（1..TCPIP_SOCKET_BUFFER_SIZE）。
 * @return E_OK 表示已入队。
 */
Std_ReturnType TcpIp_Send(uint16 sockId, const uint8 *data, uint16 len);

/**
 * @brief  从接收队列取一段数据。
 * @param  sockId    套接字号。
 * @param  data      输出缓冲。
 * @param  capacity  缓冲容量。
 * @param  received  输出实际长度（无数据时为 0）。
 * @return E_OK 表示调用成功（received 可能为 0）。
 */
Std_ReturnType TcpIp_Receive(uint16 sockId, uint8 *data, uint16 capacity,
                             uint16 *received);

/**
 * @brief  HAL：把一段数据发到网络（弱符号，默认成功）。
 * @return E_OK 表示硬件已接收。
 */
Std_ReturnType TcpIp_Hal_Transmit(uint16 sockId, const uint8 *data, uint16 len);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void TcpIp_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* TCPIP_H */
