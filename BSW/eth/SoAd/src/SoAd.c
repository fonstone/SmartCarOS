/**
 * @file    SoAd.c
 * @brief   SoAd 实现：PDU↔套接字映射 + 过滤 + TCP 连接管理/自动重连。
 */

#include "SoAd.h"
#include "TcpIp.h"
#include "PduR.h"
#include "Det.h"

#define SOAD_INVALID_SOCK_IDX       ((uint8)0xFFU)
#define SOAD_PROTO_UDP              ((uint8)17U)
#define SOAD_PROTO_TCP              ((uint8)6U)
#define SOAD_TX_BUFFER_SIZE \
    ((uint16)(SOAD_MAX_PAYLOAD + SOAD_MAX_HEADER))

typedef struct SoAd_SocketConfigType_tag {
    uint8   protocol;
    uint16  localPort;
    boolean isTcp;
    boolean isServer;
    boolean autoConnect;
    boolean autoReconnect;
    uint32  remoteAddr;
    uint16  remotePort;
} SoAd_SocketConfigType;

typedef struct SoAd_RouteConfigType_tag {
    uint8              sockIdx;
    uint16             txHeaderLen;
    uint16             rxHeaderLen;
    boolean            checkRemoteAddr;
    TcpIp_SockAddrType allowedRemote;
} SoAd_RouteConfigType;

typedef struct SoAd_SocketRuntimeType_tag {
    TcpIp_SockIdType            TcpIpSockId;
    SoAd_ConnectionStateType    State;
    uint8                       ReconnectTimer;
    boolean                     ReconnectPending;
    boolean                     EverConnected;
    SoAd_ConnectionCallbackType Callback;
} SoAd_SocketRuntimeType;

typedef struct SoAd_RouteRuntimeType_tag {
    uint8              sockIdx;
    uint16             txHeaderLen;
    uint16             rxHeaderLen;
    boolean            checkRemoteAddr;
    TcpIp_SockAddrType allowedRemote;
    boolean            hasRemote;
    TcpIp_SockAddrType remote;
    SoAd_RxHandlerType RxHandler;
} SoAd_RouteRuntimeType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/*
 * 套接字静态配置：
 *   0..2   SOME/IP UDP 30490/30500/30501
 *   3      DoIP TCP 服务端 13400（自动重连重启监听）
 *   4..7   LdCom UDP 20000..20003
 *   8      DoIP 车辆发现 UDP 13400
 *   9      UdpNm UDP 19700
 *   10     DoIP/测试用 TCP 客户端 13500 → 本机 13400（自动连接/重连）
 *   11     预留
 */
static const SoAd_SocketConfigType SoAd_SocketConfig[SOAD_NUM_SOCKETS] = {
    { SOAD_PROTO_UDP, 30490U, FALSE, FALSE, FALSE, FALSE, 0UL, 0U },
    { SOAD_PROTO_UDP, 30500U, FALSE, FALSE, FALSE, FALSE, 0UL, 0U },
    { SOAD_PROTO_UDP, 30501U, FALSE, FALSE, FALSE, FALSE, 0UL, 0U },
    { SOAD_PROTO_TCP, 13400U, TRUE,  TRUE,  FALSE, TRUE,  0UL, 0U },
    { SOAD_PROTO_UDP, 20000U, FALSE, FALSE, FALSE, FALSE, 0UL, 0U },
    { SOAD_PROTO_UDP, 20001U, FALSE, FALSE, FALSE, FALSE, 0UL, 0U },
    { SOAD_PROTO_UDP, 20002U, FALSE, FALSE, FALSE, FALSE, 0UL, 0U },
    { SOAD_PROTO_UDP, 20003U, FALSE, FALSE, FALSE, FALSE, 0UL, 0U },
    { SOAD_PROTO_UDP, 13400U, FALSE, FALSE, FALSE, FALSE, 0UL, 0U },
    { SOAD_PROTO_UDP, 19700U, FALSE, FALSE, FALSE, FALSE, 0UL, 0U },
    { SOAD_PROTO_TCP, 13500U, TRUE,  FALSE, TRUE,  TRUE,
      TCPIP_LOCAL_IP, 13400U },
    { SOAD_PROTO_UDP, 0U,     FALSE, FALSE, FALSE, FALSE, 0UL, 0U }
};

static const SoAd_RouteConfigType SoAd_RouteConfig[SOAD_NUM_PDU] = {
    { 0U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 1U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 2U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 3U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 4U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 5U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 6U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 7U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 8U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 9U,  0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { 10U, 0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { SOAD_INVALID_SOCK_IDX, 0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { SOAD_INVALID_SOCK_IDX, 0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { SOAD_INVALID_SOCK_IDX, 0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { SOAD_INVALID_SOCK_IDX, 0U, 0U, FALSE, { 0UL, 0U, { 0U } } },
    { SOAD_INVALID_SOCK_IDX, 0U, 0U, FALSE, { 0UL, 0U, { 0U } } }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static SoAd_SocketRuntimeType SoAd_Sockets[SOAD_NUM_SOCKETS];
static SoAd_RouteRuntimeType SoAd_Routes[SOAD_NUM_PDU];
static SoAd_StatisticsType SoAd_Statistics;
static uint8 SoAd_TxBuffer[SOAD_TX_BUFFER_SIZE];
static uint8 SoAd_RxBuffer[SOAD_MAX_PAYLOAD];
static boolean SoAd_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static SoAd_RouteRuntimeType *SoAd_GetRoute(PduIdType pduId)
{
    if (pduId >= SOAD_NUM_PDU) {
        return NULL_PTR;
    }
    if (SoAd_Routes[pduId].sockIdx >= (uint8)SOAD_NUM_SOCKETS) {
        return NULL_PTR;
    }
    return &SoAd_Routes[pduId];
}

static void SoAd_NotifyState(uint8 sockIdx, SoAd_ConnectionStateType state)
{
    PduIdType pdu;

    for (pdu = 0U; pdu < SOAD_NUM_PDU; ++pdu) {
        if ((SoAd_Routes[pdu].sockIdx == sockIdx) &&
            (SoAd_Sockets[sockIdx].Callback != NULL_PTR)) {
            SoAd_Sockets[sockIdx].Callback(pdu, state);
        }
    }
}

static void SoAd_ScheduleReconnect(uint8 sockIdx)
{
    if (SoAd_Sockets[sockIdx].ReconnectPending == FALSE) {
        SoAd_Sockets[sockIdx].ReconnectPending = TRUE;
        SoAd_Sockets[sockIdx].ReconnectTimer = SOAD_RECONNECT_DELAY;
    }
}

static void SoAd_CloseSocketHandle(uint8 sockIdx)
{
    if (SoAd_Sockets[sockIdx].TcpIpSockId != TCPIP_INVALID_SOCKET) {
        (void)TcpIp_CloseSocket(SoAd_Sockets[sockIdx].TcpIpSockId);
        SoAd_Sockets[sockIdx].TcpIpSockId = TCPIP_INVALID_SOCKET;
    }
}

static Std_ReturnType SoAd_OpenSocket(uint8 sockIdx)
{
    const SoAd_SocketConfigType *cfg = &SoAd_SocketConfig[sockIdx];
    TcpIp_SockAddrType addr;
    TcpIp_SockIdType sockId;
    Std_ReturnType ret;

    if ((cfg->localPort == 0U) || (cfg->protocol == SOAD_PROTO_UDP &&
                                  cfg->localPort == 0U)) {
        return E_NOT_OK;
    }
    if (SoAd_Sockets[sockIdx].TcpIpSockId != TCPIP_INVALID_SOCKET) {
        SoAd_CloseSocketHandle(sockIdx);
    }

    sockId = TcpIp_Socket(cfg->isTcp ? TCPIP_SOCK_TCP : TCPIP_SOCK_UDP,
                          TCPIP_AF_INET);
    if (sockId == TCPIP_INVALID_SOCKET) {
        return E_NOT_OK;
    }
    addr.addr = 0UL;
    addr.port = cfg->localPort;
    if (TcpIp_Bind(sockId, &addr) != E_OK) {
        (void)TcpIp_CloseSocket(sockId);
        return E_NOT_OK;
    }

    if (cfg->isTcp == TRUE) {
        if (cfg->isServer == TRUE) {
            ret = TcpIp_TcpListen(sockId);
            if (ret != E_OK) {
                (void)TcpIp_CloseSocket(sockId);
                SoAd_Sockets[sockIdx].TcpIpSockId = TCPIP_INVALID_SOCKET;
                return ret;
            }
            SoAd_Sockets[sockIdx].State = SOAD_CONN_LISTENING;
        } else if (cfg->autoConnect == TRUE) {
            addr.addr = (cfg->remoteAddr != 0UL) ? cfg->remoteAddr
                                                 : TCPIP_LOCAL_IP;
            addr.port = cfg->remotePort;
            if (addr.port == 0U) {
                (void)TcpIp_CloseSocket(sockId);
                SoAd_Sockets[sockIdx].TcpIpSockId = TCPIP_INVALID_SOCKET;
                return E_NOT_OK;
            }
            ret = TcpIp_Connect(sockId, &addr);
            if (ret != E_OK) {
                (void)TcpIp_CloseSocket(sockId);
                SoAd_Sockets[sockIdx].TcpIpSockId = TCPIP_INVALID_SOCKET;
                return ret;
            }
            SoAd_Sockets[sockIdx].State = SOAD_CONN_CONNECTING;
        } else {
            SoAd_Sockets[sockIdx].State = SOAD_CONN_CLOSED;
        }
    } else {
        SoAd_Sockets[sockIdx].State = SOAD_CONN_CONNECTED;
    }
    SoAd_Sockets[sockIdx].TcpIpSockId = sockId;
    return E_OK;
}

void SoAd_Init(void)
{
    uint8 i;
    PduIdType pdu;
    SoAd_RxHandlerType savedHandlers[SOAD_NUM_PDU];
    SoAd_ConnectionCallbackType savedCallbacks[SOAD_NUM_SOCKETS];

    for (pdu = 0U; pdu < SOAD_NUM_PDU; ++pdu) {
        savedHandlers[pdu] = SoAd_Routes[pdu].RxHandler;
    }
    for (i = 0U; i < (uint8)SOAD_NUM_SOCKETS; ++i) {
        savedCallbacks[i] = SoAd_Sockets[i].Callback;
    }
    TcpIp_Init();
    SoAd_Statistics.TxFrames = 0UL;
    SoAd_Statistics.TxErrors = 0UL;
    SoAd_Statistics.RxFrames = 0UL;
    SoAd_Statistics.RxDropped = 0UL;
    SoAd_Statistics.FilterDropped = 0UL;
    SoAd_Statistics.Connects = 0UL;
    SoAd_Statistics.Reconnects = 0UL;

    for (i = 0U; i < (uint8)SOAD_NUM_SOCKETS; ++i) {
        SoAd_Sockets[i].TcpIpSockId = TCPIP_INVALID_SOCKET;
        SoAd_Sockets[i].State = SOAD_CONN_CLOSED;
        SoAd_Sockets[i].ReconnectTimer = 0U;
        SoAd_Sockets[i].ReconnectPending = FALSE;
        SoAd_Sockets[i].EverConnected = FALSE;
        SoAd_Sockets[i].Callback = NULL_PTR;
    }
    for (pdu = 0U; pdu < SOAD_NUM_PDU; ++pdu) {
        SoAd_Routes[pdu].sockIdx = SoAd_RouteConfig[pdu].sockIdx;
        SoAd_Routes[pdu].txHeaderLen = SoAd_RouteConfig[pdu].txHeaderLen;
        SoAd_Routes[pdu].rxHeaderLen = SoAd_RouteConfig[pdu].rxHeaderLen;
        SoAd_Routes[pdu].checkRemoteAddr =
            SoAd_RouteConfig[pdu].checkRemoteAddr;
        SoAd_Routes[pdu].allowedRemote =
            SoAd_RouteConfig[pdu].allowedRemote;
        SoAd_Routes[pdu].hasRemote = FALSE;
        SoAd_Routes[pdu].remote.addr = 0UL;
        SoAd_Routes[pdu].remote.port = 0U;
        SoAd_Routes[pdu].RxHandler = savedHandlers[pdu];
    }
    for (i = 0U; i < (uint8)SOAD_NUM_SOCKETS; ++i) {
        SoAd_Sockets[i].Callback = savedCallbacks[i];
        (void)SoAd_OpenSocket(i);
    }
    SoAd_Initialized = TRUE;
}

void SoAd_DeInit(void)
{
    uint8 i;

    for (i = 0U; i < (uint8)SOAD_NUM_SOCKETS; ++i) {
        SoAd_CloseSocketHandle(i);
        SoAd_Sockets[i].State = SOAD_CONN_CLOSED;
    }
    TcpIp_DeInit();
    SoAd_Initialized = FALSE;
}

/**
 * @brief  推进单个套接字的连接状态与重连定时。
 */
static void SoAd_UpdateSocket(uint8 sockIdx)
{
    const SoAd_SocketConfigType *cfg = &SoAd_SocketConfig[sockIdx];
    SoAd_SocketRuntimeType *rt = &SoAd_Sockets[sockIdx];
    TcpIp_SocketStateType tcpState = TCPIP_SOCKET_STATE_CLOSED;

    if (rt->TcpIpSockId == TCPIP_INVALID_SOCKET) {
        if (rt->ReconnectPending == TRUE) {
            if (rt->ReconnectTimer > 0U) {
                --rt->ReconnectTimer;
            }
            if (rt->ReconnectTimer == 0U) {
                rt->ReconnectPending = FALSE;
                (void)SoAd_OpenSocket(sockIdx);
            }
        }
        return;
    }
    if (cfg->isTcp == FALSE) {
        return;
    }

    (void)TcpIp_GetSocketState(rt->TcpIpSockId, &tcpState);
    if (tcpState == TCPIP_SOCKET_STATE_ESTABLISHED) {
        if (rt->State != SOAD_CONN_CONNECTED) {
            rt->State = SOAD_CONN_CONNECTED;
            ++SoAd_Statistics.Connects;
            if (rt->EverConnected == TRUE) {
                ++SoAd_Statistics.Reconnects;
            }
            rt->EverConnected = TRUE;
            rt->ReconnectPending = FALSE;
            rt->ReconnectTimer = 0U;
            SoAd_NotifyState(sockIdx, SOAD_CONN_CONNECTED);
        }
    } else if ((tcpState == TCPIP_SOCKET_STATE_LISTEN) ||
               (tcpState == TCPIP_SOCKET_STATE_BOUND)) {
        if (rt->State != SOAD_CONN_LISTENING) {
            rt->State = SOAD_CONN_LISTENING;
            SoAd_NotifyState(sockIdx, SOAD_CONN_LISTENING);
        }
    } else if ((tcpState == TCPIP_SOCKET_STATE_SYN_SENT) ||
               (tcpState == TCPIP_SOCKET_STATE_SYN_RECEIVED)) {
        if (rt->State != SOAD_CONN_CONNECTING) {
            rt->State = SOAD_CONN_CONNECTING;
            SoAd_NotifyState(sockIdx, SOAD_CONN_CONNECTING);
        }
    } else {
        if ((rt->State == SOAD_CONN_CONNECTED) ||
            (rt->State == SOAD_CONN_CONNECTING) ||
            (rt->State == SOAD_CONN_LISTENING)) {
            rt->State = SOAD_CONN_CLOSED;
            SoAd_CloseSocketHandle(sockIdx);
            SoAd_NotifyState(sockIdx, SOAD_CONN_CLOSED);
            if ((cfg->isServer == TRUE) && (cfg->autoReconnect == TRUE)) {
                /* 服务端连接结束后立即恢复监听能力。 */
                (void)SoAd_OpenSocket(sockIdx);
            } else if ((cfg->autoReconnect == TRUE) ||
                       (cfg->autoConnect == TRUE)) {
                SoAd_ScheduleReconnect(sockIdx);
            } else {
                /* 保持关闭。 */
            }
        }
    }
}

/**
 * @brief  轮询单个套接字数据并上送映射 PDU。
 */
static void SoAd_PollSocketRx(uint8 sockIdx)
{
    const SoAd_SocketConfigType *cfg = &SoAd_SocketConfig[sockIdx];
    SoAd_SocketRuntimeType *rt = &SoAd_Sockets[sockIdx];
    PduIdType pdu;
    uint8 burst;
    uint16 received;
    TcpIp_SockAddrType remote;

    if ((rt->TcpIpSockId == TCPIP_INVALID_SOCKET) ||
        (rt->State != SOAD_CONN_CONNECTED)) {
        return;
    }
    if ((cfg->isTcp == TRUE)) {
        TcpIp_SocketStateType tcpState = TCPIP_SOCKET_STATE_CLOSED;

        (void)TcpIp_GetSocketState(rt->TcpIpSockId, &tcpState);
        if (tcpState != TCPIP_SOCKET_STATE_ESTABLISHED) {
            return;
        }
    }

    for (pdu = 0U; pdu < SOAD_NUM_PDU; ++pdu) {
        if (SoAd_Routes[pdu].sockIdx != sockIdx) {
            continue;
        }
        burst = 0U;
        while (burst < SOAD_RX_BURST) {
            received = 0U;
            remote.addr = 0UL;
            remote.port = 0U;
            if (TcpIp_ReceiveFrom(rt->TcpIpSockId, SoAd_RxBuffer,
                                  SOAD_MAX_PAYLOAD, &received,
                                  &remote) != E_OK) {
                break;
            }
            if (received == 0U) {
                break;
            }
            SoAd_RxIndicationFromSocket(rt->TcpIpSockId, SoAd_RxBuffer,
                                        received, &remote);
            ++burst;
        }
    }
}

void SoAd_MainFunction(void)
{
    uint8 i;

    if (SoAd_Initialized == FALSE) {
        return;
    }
    for (i = 0U; i < (uint8)SOAD_NUM_SOCKETS; ++i) {
        SoAd_UpdateSocket(i);
        SoAd_PollSocketRx(i);
    }
}

static Std_ReturnType SoAd_TransmitInternal(PduIdType TxPduId,
                                            const PduInfoType *PduInfoPtr,
                                            const TcpIp_SockAddrType *pDestAddr)
{
    SoAd_RouteRuntimeType *route;
    const SoAd_SocketConfigType *cfg;
    SoAd_SocketRuntimeType *rt;
    TcpIp_SockAddrType dest;
    TcpIp_SocketStateType tcpState;
    uint16 total = 0U;
    uint16 i;
    Std_ReturnType ret;

    if (SoAd_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    route = SoAd_GetRoute(TxPduId);
    if (route == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((PduInfoPtr->SduLength == 0U) ||
        (PduInfoPtr->SduLength > SOAD_MAX_PAYLOAD)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    cfg = &SoAd_SocketConfig[route->sockIdx];
    rt = &SoAd_Sockets[route->sockIdx];
    if (rt->TcpIpSockId == TCPIP_INVALID_SOCKET) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }

    if ((route->txHeaderLen > 0U) &&
        (PduInfoPtr->SduMetaDataPtr != NULL_PTR)) {
        if ((route->txHeaderLen > SOAD_MAX_HEADER) ||
            ((uint32)route->txHeaderLen + (uint32)PduInfoPtr->SduLength >
             (uint32)SOAD_TX_BUFFER_SIZE)) {
            BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT,
                           BSW_E_PARAM_LENGTH);
            return E_NOT_OK;
        }
        for (i = 0U; i < route->txHeaderLen; ++i) {
            SoAd_TxBuffer[i] = PduInfoPtr->SduMetaDataPtr[i];
        }
        total = route->txHeaderLen;
    }
    for (i = 0U; i < PduInfoPtr->SduLength; ++i) {
        if ((uint32)total + i >= (uint32)SOAD_TX_BUFFER_SIZE) {
            return E_NOT_OK;
        }
        SoAd_TxBuffer[total + i] = PduInfoPtr->SduDataPtr[i];
    }
    total = (uint16)(total + PduInfoPtr->SduLength);

    if (cfg->isTcp == TRUE) {
        (void)TcpIp_GetSocketState(rt->TcpIpSockId, &tcpState);
        if (tcpState != TCPIP_SOCKET_STATE_ESTABLISHED) {
            ++SoAd_Statistics.TxErrors;
            return E_NOT_OK;
        }
        ret = TcpIp_TcpTransmit(rt->TcpIpSockId, SoAd_TxBuffer, total);
    } else {
        if (pDestAddr != NULL_PTR) {
            dest = *pDestAddr;
        } else if (route->hasRemote == TRUE) {
            dest = route->remote;
        } else if (cfg->remotePort != 0U) {
            dest.addr = (cfg->remoteAddr != 0UL) ? cfg->remoteAddr
                                                 : TCPIP_LOCAL_IP;
            dest.port = cfg->remotePort;
        } else {
            /* 兼容旧接口：未配置远端时按本机同端口回环发送。 */
            dest.addr = TCPIP_LOCAL_IP;
            dest.port = cfg->localPort;
        }
        if (dest.addr == 0UL) {
            dest.addr = TCPIP_LOCAL_IP;
        }
        ret = TcpIp_SendTo(rt->TcpIpSockId, SoAd_TxBuffer, total, &dest);
    }
    if (ret == E_OK) {
        ++SoAd_Statistics.TxFrames;
        SoAd_TxConfirmation(TxPduId);
    } else {
        ++SoAd_Statistics.TxErrors;
    }
    return ret;
}

Std_ReturnType SoAd_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    return SoAd_TransmitInternal(TxPduId, PduInfoPtr, NULL_PTR);
}

Std_ReturnType SoAd_IfTransmit(PduIdType TxPduId,
                               const PduInfoType *PduInfoPtr)
{
    return SoAd_Transmit(TxPduId, PduInfoPtr);
}

Std_ReturnType SoAd_TransmitTo(PduIdType TxPduId,
                               const PduInfoType *PduInfoPtr,
                               const TcpIp_SockAddrType *pDestAddr)
{
    if (pDestAddr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    return SoAd_TransmitInternal(TxPduId, PduInfoPtr, pDestAddr);
}

void SoAd_TxConfirmation(PduIdType TxPduId)
{
    if (TxPduId < SOAD_NUM_PDU) {
        PduR_SoAdTxConfirmation(TxPduId);
    }
}

void SoAd_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    SoAd_RouteRuntimeType *route;

    if ((SoAd_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        return;
    }
    route = SoAd_GetRoute(RxPduId);
    if (route == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_ID);
        return;
    }
    ++SoAd_Statistics.RxFrames;
    if (route->RxHandler != NULL_PTR) {
        route->RxHandler(RxPduId, PduInfoPtr);
    } else {
        PduR_SoAdRxIndication(RxPduId, PduInfoPtr);
    }
}

void SoAd_RxIndicationFromSocket(TcpIp_SockIdType sockId, const uint8 *pData,
                                 uint16 len,
                                 const TcpIp_SockAddrType *pRemoteAddr)
{
    uint8 sockIdx;
    PduIdType pdu;
    SoAd_RouteRuntimeType *route = NULL_PTR;
    PduIdType routePdu = 0U;
    PduInfoType info;

    if ((SoAd_Initialized == FALSE) || (pData == NULL_PTR) ||
        (pRemoteAddr == NULL_PTR) || (len == 0U)) {
        return;
    }
    sockIdx = (uint8)SOAD_INVALID_SOCK_IDX;
    for (pdu = 0U; pdu < (uint16)SOAD_NUM_SOCKETS; ++pdu) {
        if ((SoAd_Sockets[pdu].TcpIpSockId == sockId) &&
            (sockId != TCPIP_INVALID_SOCKET)) {
            sockIdx = (uint8)pdu;
            break;
        }
    }
    if (sockIdx == (uint8)SOAD_INVALID_SOCK_IDX) {
        return;
    }
    for (pdu = 0U; pdu < SOAD_NUM_PDU; ++pdu) {
        if (SoAd_Routes[pdu].sockIdx == sockIdx) {
            route = &SoAd_Routes[pdu];
            routePdu = pdu;
            break;
        }
    }
    if (route == NULL_PTR) {
        ++SoAd_Statistics.RxDropped;
        return;
    }
    if (route->checkRemoteAddr == TRUE) {
        if (((route->allowedRemote.addr != 0UL) &&
             (route->allowedRemote.addr != pRemoteAddr->addr)) ||
            ((route->allowedRemote.port != 0U) &&
             (route->allowedRemote.port != pRemoteAddr->port))) {
            ++SoAd_Statistics.FilterDropped;
            return;
        }
    }
    if (len <= route->rxHeaderLen) {
        ++SoAd_Statistics.RxDropped;
        return;
    }
    info.SduDataPtr = (uint8 *)&pData[route->rxHeaderLen];
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)(len - route->rxHeaderLen);
    ++SoAd_Statistics.RxFrames;
    if (route->RxHandler != NULL_PTR) {
        route->RxHandler(routePdu, &info);
    } else {
        PduR_SoAdRxIndication(routePdu, &info);
    }
}

Std_ReturnType SoAd_GetSocketId(PduIdType pduId, uint16 *sockId)
{
    SoAd_RouteRuntimeType *route;

    if (pduId >= SOAD_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (sockId == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    route = SoAd_GetRoute(pduId);
    if (route == NULL_PTR) {
        *sockId = (uint16)TCPIP_INVALID_SOCKET;
    } else {
        *sockId = (uint16)SoAd_Sockets[route->sockIdx].TcpIpSockId;
    }
    return E_OK;
}

Std_ReturnType SoAd_RegisterRxHandler(PduIdType pduId,
                                      SoAd_RxHandlerType handler)
{
    SoAd_RouteRuntimeType *route;

    if ((pduId >= SOAD_NUM_PDU) || (SoAd_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    route = SoAd_GetRoute(pduId);
    if (route == NULL_PTR) {
        return E_NOT_OK;
    }
    route->RxHandler = handler;
    return E_OK;
}

Std_ReturnType SoAd_GetConnectionState(PduIdType pduId,
                                       SoAd_ConnectionStateType *state)
{
    SoAd_RouteRuntimeType *route;

    if ((pduId >= SOAD_NUM_PDU) || (state == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    route = SoAd_GetRoute(pduId);
    if (route == NULL_PTR) {
        return E_NOT_OK;
    }
    *state = SoAd_Sockets[route->sockIdx].State;
    return E_OK;
}

Std_ReturnType SoAd_RequestConnection(PduIdType pduId)
{
    SoAd_RouteRuntimeType *route;
    const SoAd_SocketConfigType *cfg;
    SoAd_SocketRuntimeType *rt;

    if ((pduId >= SOAD_NUM_PDU) || (SoAd_Initialized == FALSE)) {
        return E_NOT_OK;
    }
    route = SoAd_GetRoute(pduId);
    if (route == NULL_PTR) {
        return E_NOT_OK;
    }
    cfg = &SoAd_SocketConfig[route->sockIdx];
    rt = &SoAd_Sockets[route->sockIdx];
    if (cfg->isTcp == FALSE) {
        if (rt->TcpIpSockId == TCPIP_INVALID_SOCKET) {
            return SoAd_OpenSocket(route->sockIdx);
        }
        return E_OK;
    }
    if ((rt->State == SOAD_CONN_CONNECTED) ||
        (rt->State == SOAD_CONN_LISTENING) ||
        (rt->State == SOAD_CONN_CONNECTING)) {
        return E_OK;
    }
    rt->ReconnectPending = FALSE;
    rt->ReconnectTimer = 0U;
    return SoAd_OpenSocket(route->sockIdx);
}

Std_ReturnType SoAd_CloseConnection(PduIdType pduId)
{
    SoAd_RouteRuntimeType *route;
    const SoAd_SocketConfigType *cfg;
    SoAd_SocketRuntimeType *rt;
    uint8 sockIdx;

    if ((pduId >= SOAD_NUM_PDU) || (SoAd_Initialized == FALSE)) {
        return E_NOT_OK;
    }
    route = SoAd_GetRoute(pduId);
    if (route == NULL_PTR) {
        return E_NOT_OK;
    }
    sockIdx = route->sockIdx;
    cfg = &SoAd_SocketConfig[sockIdx];
    rt = &SoAd_Sockets[sockIdx];
    if (cfg->isTcp == FALSE) {
        return E_OK;
    }
    SoAd_CloseSocketHandle(sockIdx);
    if (rt->State != SOAD_CONN_CLOSED) {
        rt->State = SOAD_CONN_CLOSED;
        SoAd_NotifyState(sockIdx, SOAD_CONN_CLOSED);
    }
    if (cfg->autoReconnect == TRUE) {
        SoAd_ScheduleReconnect(sockIdx);
    }
    return E_OK;
}

Std_ReturnType SoAd_RegisterConnectionCallback(
    PduIdType pduId, SoAd_ConnectionCallbackType callback)
{
    SoAd_RouteRuntimeType *route;

    if ((pduId >= SOAD_NUM_PDU) || (SoAd_Initialized == FALSE)) {
        return E_NOT_OK;
    }
    route = SoAd_GetRoute(pduId);
    if (route == NULL_PTR) {
        return E_NOT_OK;
    }
    SoAd_Sockets[route->sockIdx].Callback = callback;
    return E_OK;
}

Std_ReturnType SoAd_SetRemoteAddr(PduIdType pduId,
                                  const TcpIp_SockAddrType *addr)
{
    SoAd_RouteRuntimeType *route;

    if ((pduId >= SOAD_NUM_PDU) || (addr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    route = SoAd_GetRoute(pduId);
    if (route == NULL_PTR) {
        return E_NOT_OK;
    }
    route->remote = *addr;
    route->hasRemote = TRUE;
    return E_OK;
}

Std_ReturnType SoAd_SetRemoteFilter(PduIdType pduId, boolean enable,
                                    const TcpIp_SockAddrType *allowed)
{
    SoAd_RouteRuntimeType *route;

    if ((pduId >= SOAD_NUM_PDU) ||
        ((enable == TRUE) && (allowed == NULL_PTR))) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    route = SoAd_GetRoute(pduId);
    if (route == NULL_PTR) {
        return E_NOT_OK;
    }
    route->checkRemoteAddr = enable;
    if (allowed != NULL_PTR) {
        route->allowedRemote = *allowed;
    } else {
        route->allowedRemote.addr = 0UL;
        route->allowedRemote.port = 0U;
    }
    return E_OK;
}

Std_ReturnType SoAd_GetStatistics(SoAd_StatisticsType *stats)
{
    if (stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = SoAd_Statistics;
    return E_OK;
}

void SoAd_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_SOAD;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
