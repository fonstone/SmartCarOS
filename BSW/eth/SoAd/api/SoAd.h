/**
 * @file    SoAd.h
 * @brief   SmartCarOs 套接字适配层（Socket Adaptor）。
 *
 * 在 PDU 与 TcpIp 套接字之间做映射：UDP/TCP 收发、头拼接/剥离、源地址过滤、
 * TCP 客户端自动连接/断线重连、服务端监听与连接状态通知，兼容既有 API。
 */

#ifndef SOAD_H
#define SOAD_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "TcpIp.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 本层 PDU 数量。 */
#define SOAD_NUM_PDU                ((PduIdType)16U)
/** @brief 本层套接字配置数量。 */
#define SOAD_NUM_SOCKETS            ((uint16)12U)
/** @brief 单个 PDU 最大长度（支持 DoIP 长报文）。 */
#define SOAD_MAX_PAYLOAD            ((uint16)1200U)
/** @brief TX 头最大长度。 */
#define SOAD_MAX_HEADER             ((uint16)32U)
/** @brief 主函数每周期为每个套接字最多取出的报文数。 */
#define SOAD_RX_BURST               ((uint8)4U)
/** @brief TCP 断线重连等待周期（主函数周期）。 */
#define SOAD_RECONNECT_DELAY        ((uint8)5U)

/** @brief 连接状态。 */
typedef uint8 SoAd_ConnectionStateType;
#define SOAD_CONN_CLOSED            ((SoAd_ConnectionStateType)0U)
#define SOAD_CONN_CONNECTING        ((SoAd_ConnectionStateType)1U)
#define SOAD_CONN_CONNECTED         ((SoAd_ConnectionStateType)2U)
#define SOAD_CONN_LISTENING         ((SoAd_ConnectionStateType)3U)

/** @brief 统计信息。 */
typedef struct SoAd_StatisticsType_tag {
    uint32 TxFrames;
    uint32 TxErrors;
    uint32 RxFrames;
    uint32 RxDropped;
    uint32 FilterDropped;
    uint32 Connects;
    uint32 Reconnects;
} SoAd_StatisticsType;

/** @brief TX PDU 配置（规范视图）。 */
typedef struct SoAd_TxPduConfigType_tag {
    TcpIp_SockIdType   sockId;
    boolean            isTcp;
    TcpIp_SockAddrType remoteAddr;
    uint16             txPduHeaderLen;
} SoAd_TxPduConfigType;

/** @brief RX 套接字映射配置（规范视图）。 */
typedef struct SoAd_RxSockConfigType_tag {
    PduIdType          rxPduId;
    boolean            checkRemoteAddr;
    TcpIp_SockAddrType allowedRemote;
} SoAd_RxSockConfigType;

/** @brief 接收处理函数原型。 */
typedef void (*SoAd_RxHandlerType)(PduIdType RxPduId,
                                   const PduInfoType *PduInfoPtr);
/** @brief 连接状态回调原型。 */
typedef void (*SoAd_ConnectionCallbackType)(PduIdType pduId,
                                            SoAd_ConnectionStateType state);

/** @brief 初始化套接字适配层（同时初始化 TcpIp 并打开全部配置套接字）。 */
void SoAd_Init(void);
/** @brief 反初始化。 */
void SoAd_DeInit(void);
/** @brief 周期主函数：连接状态维护、自动重连与套接字接收轮询。 */
void SoAd_MainFunction(void);

/** @brief 发送一个 PDU。 */
Std_ReturnType SoAd_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
/** @brief AUTOSAR 风格别名。 */
Std_ReturnType SoAd_IfTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
/** @brief 发送一个 PDU 到指定远端地址（UDP）。 */
Std_ReturnType SoAd_TransmitTo(PduIdType TxPduId,
                               const PduInfoType *PduInfoPtr,
                               const TcpIp_SockAddrType *pDestAddr);
/** @brief 发送确认入口。 */
void SoAd_TxConfirmation(PduIdType TxPduId);

/** @brief 接收指示：按 PDU 号直接上送。 */
void SoAd_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 接收指示：来自 TcpIp 套接字（带远端地址）。 */
void SoAd_RxIndicationFromSocket(TcpIp_SockIdType sockId, const uint8 *pData,
                                 uint16 len,
                                 const TcpIp_SockAddrType *pRemoteAddr);

/** @brief 读取 PDU 绑定的套接字号。 */
Std_ReturnType SoAd_GetSocketId(PduIdType pduId, uint16 *sockId);
/** @brief 注册/注销 PDU 接收处理函数。 */
Std_ReturnType SoAd_RegisterRxHandler(PduIdType pduId,
                                      SoAd_RxHandlerType handler);
/** @brief 读取连接状态。 */
Std_ReturnType SoAd_GetConnectionState(PduIdType pduId,
                                       SoAd_ConnectionStateType *state);
/** @brief 请求建立连接/启动监听。 */
Std_ReturnType SoAd_RequestConnection(PduIdType pduId);
/** @brief 关闭连接。 */
Std_ReturnType SoAd_CloseConnection(PduIdType pduId);
/** @brief 注册连接状态回调。 */
Std_ReturnType SoAd_RegisterConnectionCallback(
    PduIdType pduId, SoAd_ConnectionCallbackType callback);
/** @brief 设置 PDU 默认远端地址（UDP）。 */
Std_ReturnType SoAd_SetRemoteAddr(PduIdType pduId,
                                  const TcpIp_SockAddrType *addr);
/** @brief 设置源地址过滤白名单。 */
Std_ReturnType SoAd_SetRemoteFilter(PduIdType pduId, boolean enable,
                                    const TcpIp_SockAddrType *allowed);
/** @brief 读取统计。 */
Std_ReturnType SoAd_GetStatistics(SoAd_StatisticsType *stats);

/** @brief 读取版本信息。 */
void SoAd_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* SOAD_H */
