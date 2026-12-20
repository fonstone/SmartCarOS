/**
 * @file    TcpIp.c
 * @brief   TcpIp 实现：ARP/IPv4/UDP/TCP 轻量协议栈 + 旧回环接口兼容。
 */

#include "TcpIp.h"
#include "EthIf.h"
#include "Det.h"

#include <string.h>

#if defined(__GNUC__)
#define TCPIP_WEAK  __attribute__((weak))
#else
#define TCPIP_WEAK
#endif

#define TCPIP_IP_PROTO_ICMP     ((uint8)1U)
#define TCPIP_IP_PROTO_TCP      ((uint8)6U)
#define TCPIP_IP_PROTO_UDP      ((uint8)17U)

#define TCPIP_TCP_FIN           ((uint8)0x01U)
#define TCPIP_TCP_SYN           ((uint8)0x02U)
#define TCPIP_TCP_RST           ((uint8)0x04U)
#define TCPIP_TCP_PSH           ((uint8)0x08U)
#define TCPIP_TCP_ACK           ((uint8)0x10U)
#define TCPIP_ARP_PENDING_AGE   ((uint16)300U)
#define TCPIP_FIN_WAIT_2_LIMIT  ((uint16)500U)

typedef struct TcpIp_SegmentType_tag {
    uint8   Data[TCPIP_SOCKET_BUFFER_SIZE];
    uint16  Length;
    uint32  RemoteAddr;
    uint16  RemotePort;
    uint8   RemoteAddr6[16];
    boolean Used;
} TcpIp_SegmentType;

typedef struct TcpIp_SocketType_tag {
    TcpIp_SockType        Type;
    TcpIp_ProtocolType    Protocol;
    TcpIp_SocketStateType State;
    TcpIp_DomainType      Domain;
    boolean               Used;
    boolean               Legacy;
    boolean               IsAccepted;
    boolean               Listening;
    uint8                 ListenSock;
    uint32                LocalAddr;
    uint16                LocalPort;
    uint32                RemoteAddr;
    uint16                RemotePort;
    uint8                 LocalAddr6[16];
    uint8                 RemoteAddr6[16];
    uint8                 Backlog;
    uint8                 AcceptQueue[BSW_CFG_TCPIP_MAX_BACKLOG];
    uint8                 AcceptHead;
    uint8                 AcceptTail;
    uint8                 AcceptCount;
    TcpIp_SegmentType     TxQueue[TCPIP_SOCKET_QUEUE_DEPTH];
    uint8                 TxHead;
    uint8                 TxTail;
    uint8                 TxCount;
    TcpIp_SegmentType     RxQueue[TCPIP_SOCKET_QUEUE_DEPTH];
    uint8                 RxHead;
    uint8                 RxTail;
    uint8                 RxCount;
    uint32                TxBytes;
    uint32                RxBytes;
    uint32                SndUna;
    uint32                SndNxt;
    uint32                SndWnd;
    uint32                RcvNxt;
    uint32                RcvWnd;
    boolean               TcpInFlight;
    boolean               TcpFinInFlight;
    boolean               ClosePending;
    uint32                TcpFinSeq;
    uint16                RetransTimer;
    uint8                 RetransCount;
    uint16                SynTimer;
    uint16                FinWaitTimer;
    uint8                 TimeWaitTimer;
    boolean               CloseNotified;
    TcpIp_SocketCallbackType Callback;
} TcpIp_SocketType;

typedef struct TcpIp_ArpEntryType_tag {
    uint32  Ip;
    uint8   Mac[6];
    uint16  Age;
    boolean Valid;
    boolean Static;
} TcpIp_ArpEntryType;

typedef struct TcpIp_ArpPendingType_tag {
    uint8   Data[TCPIP_MTU];
    uint16  Length;
    uint16  Age;
    uint32  NextHop;
    boolean Used;
} TcpIp_ArpPendingType;

typedef struct TcpIp_NdpEntryType_tag {
    uint8   Ip6[16];
    uint8   Mac[6];
    uint16  Age;
    boolean Valid;
    boolean Static;
} TcpIp_NdpEntryType;

#define TCPIP_NDP_CACHE_SIZE        ((uint8)4U)
#define TCPIP_IPV6_HEADER_LENGTH    ((uint16)40U)
#define TCPIP_ICMPV6_NEXT_HEADER    ((uint8)58U)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static TcpIp_SocketType TcpIp_Sockets[TCPIP_NUM_SOCKETS];
static TcpIp_ArpEntryType TcpIp_ArpCache[TCPIP_ARP_CACHE_SIZE];
static TcpIp_NdpEntryType TcpIp_NdpCache[TCPIP_NDP_CACHE_SIZE];
static TcpIp_ArpPendingType TcpIp_ArpPending[TCPIP_ARP_PENDING_COUNT];
static TcpIp_StatisticsType TcpIp_Statistics;
static uint8 TcpIp_IpTxBuffer[TCPIP_MTU];
static uint8 TcpIp_LoopPacket[TCPIP_MTU];
static uint8 TcpIp_TransportBuffer[TCPIP_MTU];
static uint8 TcpIp_IcmpBuffer[TCPIP_MTU];
static uint8 TcpIp_ArpBuffer[28];
static uint8 TcpIp_FragBuffer[TCPIP_MTU];
static uint32 TcpIp_LocalIp;
static uint32 TcpIp_Netmask;
static uint32 TcpIp_GatewayIp;
static uint8 TcpIp_LocalIpv6[TCPIP_IPV6_ADDR_LEN];
static uint8 TcpIp_Ipv6Prefix;
static uint16 TcpIp_IpId;
static uint32 TcpIp_Tick;
static boolean TcpIp_FragActive;
static uint16 TcpIp_FragId;
static uint32 TcpIp_FragSrc;
static uint32 TcpIp_FragDst;
static uint8 TcpIp_FragProtocol;
static uint16 TcpIp_FragExpected;
static uint16 TcpIp_FragReceived;
static boolean TcpIp_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static void TcpIp_HandleIpv4(const uint8 *packet, uint16 len);
static void TcpIp_HandleIpv6(const uint8 *packet, uint16 len);
static Std_ReturnType TcpIp_SendTcpSegment(TcpIp_SocketType *sock,
                                           uint8 flags, uint32 seq,
                                           uint32 ack, const uint8 *data,
                                           uint16 len);
static Std_ReturnType TcpIp_IpTransmit6(const uint8 *dstIp6, uint8 protocol,
                                        const uint8 *payload,
                                        uint16 payloadLen);
static Std_ReturnType TcpIp_IpTransmit6From(const uint8 *srcIp6,
                                            const uint8 *dstIp6,
                                            uint8 protocol,
                                            const uint8 *payload,
                                            uint16 payloadLen);
static void TcpIp_HandleTcpEx(TcpIp_DomainType domain, uint32 srcIp,
                              uint32 dstIp, const uint8 *srcIp6,
                              const uint8 *dstIp6, const uint8 *data,
                              uint16 len);
static void TcpIp_HandleUdp6(const uint8 *srcIp6, const uint8 *dstIp6,
                             const uint8 *data, uint16 len);
static Std_ReturnType TcpIp_SendNeighborSolicitation(const uint8 *target6);

TCPIP_WEAK Std_ReturnType TcpIp_Hal_Transmit(uint16 sockId, const uint8 *data,
                                             uint16 len)
{
    (void)sockId;
    (void)data;
    (void)len;
    return E_OK;
}

/*==============================================================================
 * 基础字节序与校验和
 *============================================================================*/
static uint16 TcpIp_ReadBe16(const uint8 *data)
{
    return (uint16)(((uint16)data[0] << 8U) | (uint16)data[1]);
}

static uint32 TcpIp_ReadBe32(const uint8 *data)
{
    return ((uint32)data[0] << 24U) | ((uint32)data[1] << 16U) |
           ((uint32)data[2] << 8U) | (uint32)data[3];
}

static void TcpIp_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8U);
    data[1] = (uint8)(value & 0xFFU);
}

static void TcpIp_WriteBe32(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value >> 24U);
    data[1] = (uint8)((value >> 16U) & 0xFFU);
    data[2] = (uint8)((value >> 8U) & 0xFFU);
    data[3] = (uint8)(value & 0xFFU);
}

static void TcpIp_CopyBytes(uint8 *dst, const uint8 *src, uint16 len)
{
    uint16 i;

    for (i = 0U; i < len; ++i) {
        dst[i] = src[i];
    }
}

static uint32 TcpIp_ChecksumAdd(uint32 sum, const uint8 *data, uint16 len)
{
    uint16 i = 0U;

    while ((uint16)(i + 1U) < len) {
        sum += (uint32)TcpIp_ReadBe16(&data[i]);
        i = (uint16)(i + 2U);
    }
    if (i < len) {
        sum += ((uint32)data[i] << 8U);
    }
    return sum;
}

static uint16 TcpIp_ChecksumFold(uint32 sum)
{
    while ((sum >> 16U) != 0UL) {
        sum = (sum & 0xFFFFUL) + (sum >> 16U);
    }
    return (uint16)(~sum);
}

static uint16 TcpIp_TransportChecksum(uint8 protocol, uint32 srcIp,
                                      uint32 dstIp, const uint8 *data,
                                      uint16 len)
{
    uint32 sum = 0UL;

    sum += (uint32)((srcIp >> 16U) & 0xFFFFU);
    sum += (uint32)(srcIp & 0xFFFFU);
    sum += (uint32)((dstIp >> 16U) & 0xFFFFU);
    sum += (uint32)(dstIp & 0xFFFFU);
    sum += (uint32)protocol;
    sum += (uint32)len;
    sum = TcpIp_ChecksumAdd(sum, data, len);
    return TcpIp_ChecksumFold(sum);
}

static void TcpIp_Notify(TcpIp_SockIdType sockId, TcpIp_SocketEventType event)
{
    if (TcpIp_Sockets[sockId].Callback != NULL_PTR) {
        TcpIp_Sockets[sockId].Callback(sockId, event);
    }
}

static void TcpIp_NotifyClosed(TcpIp_SockIdType sockId)
{
    if (TcpIp_Sockets[sockId].CloseNotified == FALSE) {
        TcpIp_Sockets[sockId].CloseNotified = TRUE;
        TcpIp_Notify(sockId, TCPIP_EVENT_CLOSED);
    }
}

/**
 * @brief  清空套接字收发队列。
 */
static void TcpIp_ResetQueues(TcpIp_SocketType *socket)
{
    uint8 i;

    for (i = 0U; i < TCPIP_SOCKET_QUEUE_DEPTH; ++i) {
        socket->TxQueue[i].Used = FALSE;
        socket->TxQueue[i].Length = 0U;
        socket->RxQueue[i].Used = FALSE;
        socket->RxQueue[i].Length = 0U;
    }
    socket->TxHead = 0U;
    socket->TxTail = 0U;
    socket->TxCount = 0U;
    socket->RxHead = 0U;
    socket->RxTail = 0U;
    socket->RxCount = 0U;
}

static void TcpIp_ResetSocket(TcpIp_SocketType *socket)
{
    socket->Type = TCPIP_SOCK_UDP;
    socket->Protocol = TCPIP_PROTOCOL_UDP;
    socket->State = TCPIP_SOCKET_STATE_CLOSED;
    socket->Domain = TCPIP_AF_INET;
    socket->Used = FALSE;
    socket->Legacy = FALSE;
    socket->IsAccepted = FALSE;
    socket->Listening = FALSE;
    socket->ListenSock = 0U;
    socket->LocalAddr = 0UL;
    socket->LocalPort = 0U;
    socket->RemoteAddr = 0UL;
    socket->RemotePort = 0U;
    (void)memset(socket->LocalAddr6, 0, sizeof(socket->LocalAddr6));
    (void)memset(socket->RemoteAddr6, 0, sizeof(socket->RemoteAddr6));
    socket->Backlog = (uint8)BSW_CFG_TCPIP_MAX_BACKLOG;
    socket->AcceptHead = 0U;
    socket->AcceptTail = 0U;
    socket->AcceptCount = 0U;
    socket->TxBytes = 0UL;
    socket->RxBytes = 0UL;
    socket->SndUna = 0UL;
    socket->SndNxt = 0UL;
    socket->SndWnd = 1024UL;
    socket->RcvNxt = 0UL;
    socket->RcvWnd = 1024UL;
    socket->TcpInFlight = FALSE;
    socket->TcpFinInFlight = FALSE;
    socket->ClosePending = FALSE;
    socket->TcpFinSeq = 0UL;
    socket->RetransTimer = 0U;
    socket->RetransCount = 0U;
    socket->SynTimer = 0U;
    socket->FinWaitTimer = 0U;
    socket->TimeWaitTimer = 0U;
    socket->CloseNotified = FALSE;
    socket->Callback = NULL_PTR;
    TcpIp_ResetQueues(socket);
}

/*==============================================================================
 * ARP 与以太网下发
 *============================================================================*/
static void TcpIp_UpdateArpEntry(uint32 ip, const uint8 *mac, boolean isStatic)
{
    uint8 i;
    uint8 slot = TCPIP_ARP_CACHE_SIZE;
    uint8 oldestSlot = TCPIP_ARP_CACHE_SIZE;
    uint16 oldestAge = 0U;

    for (i = 0U; i < TCPIP_ARP_CACHE_SIZE; ++i) {
        if ((TcpIp_ArpCache[i].Valid == TRUE) &&
            (TcpIp_ArpCache[i].Ip == ip)) {
            if ((TcpIp_ArpCache[i].Static == TRUE) && (isStatic == FALSE)) {
                return;
            }
            TcpIp_CopyBytes(TcpIp_ArpCache[i].Mac, mac, 6U);
            TcpIp_ArpCache[i].Age = 0U;
            if (isStatic == TRUE) {
                TcpIp_ArpCache[i].Static = TRUE;
            }
            return;
        }
        if (TcpIp_ArpCache[i].Valid == FALSE) {
            if (slot == TCPIP_ARP_CACHE_SIZE) {
                slot = i;
            }
        } else if (TcpIp_ArpCache[i].Static == FALSE) {
            if ((oldestSlot == TCPIP_ARP_CACHE_SIZE) ||
                (TcpIp_ArpCache[i].Age >= oldestAge)) {
                oldestSlot = i;
                oldestAge = TcpIp_ArpCache[i].Age;
            }
        }
    }
    if (slot == TCPIP_ARP_CACHE_SIZE) {
        if (oldestSlot != TCPIP_ARP_CACHE_SIZE) {
            slot = oldestSlot;
        } else if (isStatic == TRUE) {
            slot = 0U;
        } else {
            return;
        }
    }
    TcpIp_ArpCache[slot].Ip = ip;
    TcpIp_CopyBytes(TcpIp_ArpCache[slot].Mac, mac, 6U);
    TcpIp_ArpCache[slot].Age = 0U;
    TcpIp_ArpCache[slot].Valid = TRUE;
    TcpIp_ArpCache[slot].Static = isStatic;
}

static boolean TcpIp_LookupArp(uint32 ip, uint8 *mac)
{
    uint8 i;

    for (i = 0U; i < TCPIP_ARP_CACHE_SIZE; ++i) {
        if ((TcpIp_ArpCache[i].Valid == TRUE) &&
            (TcpIp_ArpCache[i].Ip == ip)) {
            TcpIp_CopyBytes(mac, TcpIp_ArpCache[i].Mac, 6U);
            return TRUE;
        }
    }
    return FALSE;
}

static Std_ReturnType TcpIp_SendArpRequest(uint32 targetIp)
{
    PduInfoType info;
    uint8 localMac[6];
    uint8 broadcastMac[6] = { 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU };
    uint8 i;

    Eth_GetMacAddr(0U, localMac);
    for (i = 0U; i < 6U; ++i) {
        TcpIp_ArpBuffer[i] = 0U;
    }
    TcpIp_ArpBuffer[0] = 0x00U;
    TcpIp_ArpBuffer[1] = 0x01U;
    TcpIp_ArpBuffer[2] = 0x08U;
    TcpIp_ArpBuffer[3] = 0x00U;
    TcpIp_ArpBuffer[4] = 6U;
    TcpIp_ArpBuffer[5] = 4U;
    TcpIp_ArpBuffer[6] = 0x00U;
    TcpIp_ArpBuffer[7] = 0x01U;
    TcpIp_CopyBytes(&TcpIp_ArpBuffer[8], localMac, 6U);
    TcpIp_WriteBe32(&TcpIp_ArpBuffer[14], TcpIp_LocalIp);
    TcpIp_WriteBe32(&TcpIp_ArpBuffer[24], targetIp);

    info.SduDataPtr = TcpIp_ArpBuffer;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 28U;
    if (EthIf_TransmitEx(ETHIF_PDU_ARP, &info, broadcastMac, 0U, 0U) == E_OK) {
        ++TcpIp_Statistics.ArpRequests;
        return E_OK;
    }
    return E_NOT_OK;
}

static void TcpIp_FlushPending(uint32 ip, const uint8 *mac)
{
    uint8 i;
    PduInfoType info;

    for (i = 0U; i < TCPIP_ARP_PENDING_COUNT; ++i) {
        if ((TcpIp_ArpPending[i].Used == TRUE) &&
            (TcpIp_ArpPending[i].NextHop == ip)) {
            info.SduDataPtr = TcpIp_ArpPending[i].Data;
            info.SduMetaDataPtr = NULL_PTR;
            info.SduLength = TcpIp_ArpPending[i].Length;
            (void)EthIf_TransmitEx(ETHIF_PDU_IPV4, &info, mac, 0U, 0U);
            TcpIp_ArpPending[i].Used = FALSE;
        }
    }
}

static void TcpIp_HandleArp(const uint8 *payload, uint16 len)
{
    uint32 senderIp;
    uint32 targetIp;
    uint8 senderMac[6];
    uint8 localMac[6];
    uint16 op;

    if (len < 28U) {
        return;
    }
    if ((TcpIp_ReadBe16(&payload[0]) != 1U) ||
        (TcpIp_ReadBe16(&payload[2]) != 0x0800U) ||
        (payload[4] != 6U) || (payload[5] != 4U)) {
        return;
    }
    op = TcpIp_ReadBe16(&payload[6]);
    TcpIp_CopyBytes(senderMac, &payload[8], 6U);
    senderIp = TcpIp_ReadBe32(&payload[14]);
    targetIp = TcpIp_ReadBe32(&payload[24]);

    if ((targetIp != TcpIp_LocalIp) &&
        (op == 2U)) {
        return;
    }
    TcpIp_UpdateArpEntry(senderIp, senderMac, FALSE);
    TcpIp_FlushPending(senderIp, senderMac);

    if (op == 2U) {
        ++TcpIp_Statistics.ArpReplies;
    } else if ((op == 1U) && (targetIp == TcpIp_LocalIp)) {
        PduInfoType info;

        Eth_GetMacAddr(0U, localMac);
        TcpIp_ArpBuffer[6] = 0x00U;
        TcpIp_ArpBuffer[7] = 0x02U;
        TcpIp_CopyBytes(&TcpIp_ArpBuffer[8], localMac, 6U);
        TcpIp_WriteBe32(&TcpIp_ArpBuffer[14], TcpIp_LocalIp);
        TcpIp_CopyBytes(&TcpIp_ArpBuffer[18], senderMac, 6U);
        TcpIp_WriteBe32(&TcpIp_ArpBuffer[24], senderIp);
        info.SduDataPtr = TcpIp_ArpBuffer;
        info.SduMetaDataPtr = NULL_PTR;
        info.SduLength = 28U;
        (void)EthIf_TransmitEx(ETHIF_PDU_ARP, &info, senderMac, 0U, 0U);
    } else {
        /* 忽略非目标 ARP 请求。 */
    }
}

static boolean TcpIp_IsBroadcast(uint32 ip)
{
    uint32 subnetBroadcast = (TcpIp_LocalIp & TcpIp_Netmask) |
                             (~TcpIp_Netmask);

    return ((ip == TCPIP_BROADCAST_IP) || (ip == subnetBroadcast)) ? TRUE
                                                                   : FALSE;
}

static boolean TcpIp_IsMulticast(uint32 ip)
{
    return ((ip & 0xF0000000UL) == 0xE0000000UL) ? TRUE : FALSE;
}

static void TcpIp_MulticastMac(uint32 ip, uint8 *mac)
{
    mac[0] = 0x01U;
    mac[1] = 0x00U;
    mac[2] = 0x5EU;
    mac[3] = (uint8)((ip >> 16U) & 0x7FU);
    mac[4] = (uint8)((ip >> 8U) & 0xFFU);
    mac[5] = (uint8)(ip & 0xFFU);
}

/**
 * @brief  发送完整 IPv4 报文（本地回环 / ARP 解析 / 广播 / 组播）。
 */
static Std_ReturnType TcpIp_SendIpv4Frame(uint32 dstIp, const uint8 *packet,
                                          uint16 len)
{
    PduInfoType info;
    uint8 mac[6];
    uint32 nextHop;
    uint8 i;
    uint8 bcast[6] = { 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU };

    if ((dstIp == TcpIp_LocalIp) ||
        (dstIp == TCPIP_IPV4(127U, 0U, 0U, 1U))) {
        TcpIp_CopyBytes(TcpIp_LoopPacket, packet, len);
        TcpIp_HandleIpv4(TcpIp_LoopPacket, len);
        return E_OK;
    }

    info.SduDataPtr = (uint8 *)packet;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = len;

    if (TcpIp_IsBroadcast(dstIp) == TRUE) {
        return EthIf_TransmitEx(ETHIF_PDU_IPV4, &info, bcast, 0U, 0U);
    }
    if (TcpIp_IsMulticast(dstIp) == TRUE) {
        TcpIp_MulticastMac(dstIp, mac);
        return EthIf_TransmitEx(ETHIF_PDU_IPV4, &info, mac, 0U, 0U);
    }

    nextHop = (((dstIp & TcpIp_Netmask) ==
                (TcpIp_LocalIp & TcpIp_Netmask)) ? dstIp : TcpIp_GatewayIp);
    if (TcpIp_LookupArp(nextHop, mac) == TRUE) {
        return EthIf_TransmitEx(ETHIF_PDU_IPV4, &info, mac, 0U, 0U);
    }

    ++TcpIp_Statistics.ArpMisses;
    {
        uint8 slot = TCPIP_ARP_PENDING_COUNT;
        uint8 oldestSlot = 0U;
        uint16 oldestAge = 0U;

        for (i = 0U; i < TCPIP_ARP_PENDING_COUNT; ++i) {
            if (TcpIp_ArpPending[i].Used == FALSE) {
                slot = i;
                break;
            }
            if ((i == 0U) || (TcpIp_ArpPending[i].Age >= oldestAge)) {
                oldestAge = TcpIp_ArpPending[i].Age;
                oldestSlot = i;
            }
        }
        if (slot >= TCPIP_ARP_PENDING_COUNT) {
            slot = oldestSlot;
        }
        TcpIp_CopyBytes(TcpIp_ArpPending[slot].Data, packet, len);
        TcpIp_ArpPending[slot].Length = len;
        TcpIp_ArpPending[slot].Age = 0U;
        TcpIp_ArpPending[slot].NextHop = nextHop;
        TcpIp_ArpPending[slot].Used = TRUE;
        return TcpIp_SendArpRequest(nextHop);
    }
}

static Std_ReturnType TcpIp_IpTransmit(uint32 dstIp, uint8 protocol,
                                       const uint8 *payload, uint16 payloadLen)
{
    uint16 totalLen;

    if (payloadLen > (uint16)(TCPIP_MTU - 20U)) {
        return E_NOT_OK;
    }
    totalLen = (uint16)(20U + payloadLen);
    TcpIp_IpTxBuffer[0] = 0x45U;
    TcpIp_IpTxBuffer[1] = 0x00U;
    TcpIp_WriteBe16(&TcpIp_IpTxBuffer[2], totalLen);
    ++TcpIp_IpId;
    TcpIp_WriteBe16(&TcpIp_IpTxBuffer[4], TcpIp_IpId);
    TcpIp_WriteBe16(&TcpIp_IpTxBuffer[6], 0x4000U);
    TcpIp_IpTxBuffer[8] = 64U;
    TcpIp_IpTxBuffer[9] = protocol;
    TcpIp_IpTxBuffer[10] = 0U;
    TcpIp_IpTxBuffer[11] = 0U;
    TcpIp_WriteBe32(&TcpIp_IpTxBuffer[12], TcpIp_LocalIp);
    TcpIp_WriteBe32(&TcpIp_IpTxBuffer[16], dstIp);
    TcpIp_WriteBe16(&TcpIp_IpTxBuffer[10],
                    TcpIp_ChecksumFold(TcpIp_ChecksumAdd(0UL, TcpIp_IpTxBuffer,
                                                         20U)));
    TcpIp_CopyBytes(&TcpIp_IpTxBuffer[20], payload, payloadLen);
    return TcpIp_SendIpv4Frame(dstIp, TcpIp_IpTxBuffer, totalLen);
}

/*==============================================================================
 * IPv6 / ICMPv6 / NDP
 *============================================================================*/
static uint8 TcpIp_Ipv6PendingData[TCPIP_MTU];
static uint16 TcpIp_Ipv6PendingLength;
static uint8 TcpIp_Ipv6PendingTarget[16];
static boolean TcpIp_Ipv6PendingUsed;

static uint16 TcpIp_TransportChecksum6(uint8 protocol, const uint8 *srcIp6,
                                       const uint8 *dstIp6, const uint8 *data,
                                       uint16 len)
{
    uint32 sum = 0UL;
    uint16 i;

    for (i = 0U; i < 16U; i = (uint16)(i + 2U)) {
        sum += (uint32)TcpIp_ReadBe16(&srcIp6[i]);
        sum += (uint32)TcpIp_ReadBe16(&dstIp6[i]);
    }
    sum += (uint32)((len >> 16U) & 0xFFFFU);
    sum += (uint32)(len & 0xFFFFU);
    sum += (uint32)protocol;
    sum = TcpIp_ChecksumAdd(sum, data, len);
    return TcpIp_ChecksumFold(sum);
}

static boolean TcpIp_IsZero6(const uint8 *addr)
{
    uint8 i;

    for (i = 0U; i < 16U; ++i) {
        if (addr[i] != 0U) {
            return FALSE;
        }
    }
    return TRUE;
}

static boolean TcpIp_IsLoopback6(const uint8 *addr)
{
    uint8 i;

    for (i = 0U; i < 15U; ++i) {
        if (addr[i] != 0U) {
            return FALSE;
        }
    }
    return (addr[15] == 1U) ? TRUE : FALSE;
}

static boolean TcpIp_IsLocal6(const uint8 *addr)
{
    return ((memcmp(addr, TcpIp_LocalIpv6, 16U) == 0) ||
            (TcpIp_IsLoopback6(addr) != FALSE)) ? TRUE : FALSE;
}

static boolean TcpIp_IsMulticast6(const uint8 *addr)
{
    return (addr[0] == 0xFFU) ? TRUE : FALSE;
}

static void TcpIp_UpdateNdpEntry(const uint8 *ip6, const uint8 *mac,
                                 boolean isStatic)
{
    uint8 i;
    uint8 slot = TCPIP_NDP_CACHE_SIZE;
    uint8 oldest = TCPIP_NDP_CACHE_SIZE;
    uint16 oldestAge = 0U;

    for (i = 0U; i < TCPIP_NDP_CACHE_SIZE; ++i) {
        if ((TcpIp_NdpCache[i].Valid != FALSE) &&
            (memcmp(TcpIp_NdpCache[i].Ip6, ip6, 16U) == 0)) {
            if ((TcpIp_NdpCache[i].Static != FALSE) && (isStatic == FALSE)) {
                return;
            }
            memcpy(TcpIp_NdpCache[i].Mac, mac, 6U);
            TcpIp_NdpCache[i].Age = 0U;
            if (isStatic != FALSE) {
                TcpIp_NdpCache[i].Static = TRUE;
            }
            return;
        }
        if (TcpIp_NdpCache[i].Valid == FALSE) {
            if (slot == TCPIP_NDP_CACHE_SIZE) {
                slot = i;
            }
        } else if ((TcpIp_NdpCache[i].Static == FALSE) &&
                   ((oldest == TCPIP_NDP_CACHE_SIZE) ||
                    (TcpIp_NdpCache[i].Age >= oldestAge))) {
            oldest = i;
            oldestAge = TcpIp_NdpCache[i].Age;
        }
    }
    if (slot == TCPIP_NDP_CACHE_SIZE) {
        slot = oldest;
    }
    if (slot < TCPIP_NDP_CACHE_SIZE) {
        memcpy(TcpIp_NdpCache[slot].Ip6, ip6, 16U);
        memcpy(TcpIp_NdpCache[slot].Mac, mac, 6U);
        TcpIp_NdpCache[slot].Age = 0U;
        TcpIp_NdpCache[slot].Valid = TRUE;
        TcpIp_NdpCache[slot].Static = isStatic;
    }
}

static boolean TcpIp_LookupNdp(const uint8 *ip6, uint8 *mac)
{
    uint8 i;

    for (i = 0U; i < TCPIP_NDP_CACHE_SIZE; ++i) {
        if ((TcpIp_NdpCache[i].Valid != FALSE) &&
            (memcmp(TcpIp_NdpCache[i].Ip6, ip6, 16U) == 0)) {
            memcpy(mac, TcpIp_NdpCache[i].Mac, 6U);
            return TRUE;
        }
    }
    return FALSE;
}

static Std_ReturnType TcpIp_SendIpv6Frame(const uint8 *dstIp6,
                                          const uint8 *packet, uint16 len)
{
    PduInfoType info;
    uint8 mac[6];
    uint8 mcastMac[6];

    if (TcpIp_IsLocal6(dstIp6) != FALSE) {
        if (len > TCPIP_MTU) {
            return E_NOT_OK;
        }
        memcpy(TcpIp_LoopPacket, packet, len);
        TcpIp_HandleIpv6(TcpIp_LoopPacket, len);
        return E_OK;
    }
    info.SduDataPtr = (uint8 *)packet;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = len;
    if (TcpIp_IsMulticast6(dstIp6) != FALSE) {
        mcastMac[0] = 0x33U;
        mcastMac[1] = 0x33U;
        mcastMac[2] = dstIp6[12];
        mcastMac[3] = dstIp6[13];
        mcastMac[4] = dstIp6[14];
        mcastMac[5] = dstIp6[15];
        return EthIf_TransmitEx(ETHIF_PDU_IPV6, &info, mcastMac, 0U, 0U);
    }
    if (TcpIp_LookupNdp(dstIp6, mac) == FALSE) {
        if (TcpIp_Ipv6PendingUsed == FALSE) {
            uint8 solicited[16];

            memcpy(solicited, dstIp6, 16U);
            solicited[0] = 0xFFU;
            solicited[1] = 0x02U;
            solicited[2] = 0U;
            solicited[3] = 0U;
            solicited[4] = 0U;
            solicited[5] = 0U;
            solicited[6] = 0U;
            solicited[7] = 0U;
            solicited[8] = 0U;
            solicited[9] = 0U;
            solicited[10] = 0U;
            solicited[11] = 1U;
            solicited[12] = 0xFFU;
            solicited[13] = dstIp6[13];
            solicited[14] = dstIp6[14];
            solicited[15] = dstIp6[15];
            (void)TcpIp_SendNeighborSolicitation(solicited);
            memcpy(TcpIp_Ipv6PendingTarget, dstIp6, 16U);
            memcpy(TcpIp_Ipv6PendingData, packet, len);
            TcpIp_Ipv6PendingLength = len;
            TcpIp_Ipv6PendingUsed = TRUE;
        }
        return E_NOT_OK;
    }
    return EthIf_TransmitEx(ETHIF_PDU_IPV6, &info, mac, 0U, 0U);
}

static Std_ReturnType TcpIp_IpTransmit6From(const uint8 *srcIp6,
                                            const uint8 *dstIp6,
                                            uint8 protocol,
                                            const uint8 *payload,
                                            uint16 payloadLen)
{
    uint16 totalLen;

    if (payloadLen > (uint16)(TCPIP_MTU - TCPIP_IPV6_HEADER_LENGTH)) {
        return E_NOT_OK;
    }
    totalLen = (uint16)(TCPIP_IPV6_HEADER_LENGTH + payloadLen);
    TcpIp_IpTxBuffer[0] = 0x60U;
    TcpIp_IpTxBuffer[1] = 0U;
    TcpIp_IpTxBuffer[2] = 0U;
    TcpIp_IpTxBuffer[3] = 0U;
    TcpIp_WriteBe16(&TcpIp_IpTxBuffer[4], payloadLen);
    TcpIp_IpTxBuffer[6] = protocol;
    TcpIp_IpTxBuffer[7] = 64U;
    memcpy(&TcpIp_IpTxBuffer[8], srcIp6, 16U);
    memcpy(&TcpIp_IpTxBuffer[24], dstIp6, 16U);
    memcpy(&TcpIp_IpTxBuffer[40], payload, payloadLen);
    return TcpIp_SendIpv6Frame(dstIp6, TcpIp_IpTxBuffer, totalLen);
}

static Std_ReturnType TcpIp_IpTransmit6(const uint8 *dstIp6, uint8 protocol,
                                        const uint8 *payload,
                                        uint16 payloadLen)
{
    return TcpIp_IpTransmit6From(TcpIp_LocalIpv6, dstIp6, protocol, payload,
                                 payloadLen);
}

static Std_ReturnType TcpIp_SendNeighborSolicitation(const uint8 *target6)
{
    uint8 ns[32];
    uint8 src6[16];
    uint8 mac[6];
    PduInfoType info;
    uint8 mcast[6];
    uint16 checksum;

    memset(ns, 0, sizeof(ns));
    ns[0] = 135U;
    ns[1] = 0U;
    memcpy(&ns[8], target6, 16U);
    ns[24] = 1U;
    ns[25] = 1U;
    Eth_GetMacAddr(0U, mac);
    memcpy(&ns[26], mac, 6U);
    if (TcpIp_IsZero6(TcpIp_LocalIpv6) == FALSE) {
        memcpy(src6, TcpIp_LocalIpv6, 16U);
    } else {
        memset(src6, 0, 16U);
    }
    checksum = TcpIp_TransportChecksum6(TCPIP_ICMPV6_NEXT_HEADER, src6,
                                        target6, ns, 32U);
    TcpIp_WriteBe16(&ns[2], checksum);
    memset(TcpIp_IpTxBuffer, 0, TCPIP_IPV6_HEADER_LENGTH);
    TcpIp_IpTxBuffer[0] = 0x60U;
    TcpIp_WriteBe16(&TcpIp_IpTxBuffer[4], 32U);
    TcpIp_IpTxBuffer[6] = TCPIP_ICMPV6_NEXT_HEADER;
    TcpIp_IpTxBuffer[7] = 255U;
    memcpy(&TcpIp_IpTxBuffer[8], src6, 16U);
    memcpy(&TcpIp_IpTxBuffer[24], target6, 16U);
    memcpy(&TcpIp_IpTxBuffer[40], ns, 32U);
    info.SduDataPtr = TcpIp_IpTxBuffer;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)(TCPIP_IPV6_HEADER_LENGTH + 32U);
    mcast[0] = 0x33U;
    mcast[1] = 0x33U;
    mcast[2] = target6[12];
    mcast[3] = target6[13];
    mcast[4] = target6[14];
    mcast[5] = target6[15];
    ++TcpIp_Statistics.NdpSent;
    return EthIf_TransmitEx(ETHIF_PDU_IPV6, &info, mcast, 0U, 0U);
}

static void TcpIp_HandleIcmpv6(const uint8 *srcIp6, const uint8 *dstIp6,
                               const uint8 *data, uint16 len)
{
    uint16 checksum;
    uint8 mac[6];

    if (len < 8U) {
        return;
    }
    if ((TcpIp_TransportChecksum6(TCPIP_ICMPV6_NEXT_HEADER, srcIp6, dstIp6,
                                  data, len)) != 0U) {
        return;
    }
    if ((data[0] == 128U) && (data[1] == 0U)) {
        if (len > TCPIP_MTU) {
            return;
        }
        memcpy(TcpIp_IcmpBuffer, data, len);
        TcpIp_IcmpBuffer[0] = 129U;
        TcpIp_IcmpBuffer[2] = 0U;
        TcpIp_IcmpBuffer[3] = 0U;
        checksum = TcpIp_TransportChecksum6(TCPIP_ICMPV6_NEXT_HEADER,
                                            TcpIp_LocalIpv6, srcIp6,
                                            TcpIp_IcmpBuffer, len);
        TcpIp_WriteBe16(&TcpIp_IcmpBuffer[2], checksum);
        (void)TcpIp_IpTransmit6(srcIp6, TCPIP_ICMPV6_NEXT_HEADER,
                                TcpIp_IcmpBuffer, len);
        ++TcpIp_Statistics.Icmpv6Echo;
    } else if ((data[0] == 135U) && (len >= 24U)) {
        boolean hasSrcOption = FALSE;

        if ((len >= 32U) && (data[24] == 1U) && (data[25] == 1U)) {
            memcpy(mac, &data[26], 6U);
            TcpIp_UpdateNdpEntry(srcIp6, mac, FALSE);
            hasSrcOption = TRUE;
        }
        ++TcpIp_Statistics.NdpReceived;
        if (memcmp(&data[8], TcpIp_LocalIpv6, 16U) == 0) {
            uint8 na[32];

            memset(na, 0, sizeof(na));
            na[0] = 136U;
            na[4] = 0x60U;
            memcpy(&na[8], TcpIp_LocalIpv6, 16U);
            na[24] = 2U;
            na[25] = 1U;
            Eth_GetMacAddr(0U, mac);
            memcpy(&na[26], mac, 6U);
            checksum = TcpIp_TransportChecksum6(TCPIP_ICMPV6_NEXT_HEADER,
                                                TcpIp_LocalIpv6, srcIp6,
                                                na, 32U);
            TcpIp_WriteBe16(&na[2], checksum);
            (void)TcpIp_IpTransmit6(srcIp6, TCPIP_ICMPV6_NEXT_HEADER, na,
                                    32U);
        }
        (void)hasSrcOption;
    } else if ((data[0] == 136U) && (len >= 24U)) {
        if ((len >= 32U) && (data[24] == 2U) && (data[25] == 1U)) {
            memcpy(mac, &data[26], 6U);
            TcpIp_UpdateNdpEntry(srcIp6, mac, FALSE);
            ++TcpIp_Statistics.NdpReceived;
            if ((TcpIp_Ipv6PendingUsed != FALSE) &&
                (memcmp(srcIp6, TcpIp_Ipv6PendingTarget, 16U) == 0)) {
                PduInfoType info;

                info.SduDataPtr = TcpIp_Ipv6PendingData;
                info.SduMetaDataPtr = NULL_PTR;
                info.SduLength = TcpIp_Ipv6PendingLength;
                TcpIp_Ipv6PendingUsed = FALSE;
                (void)EthIf_TransmitEx(ETHIF_PDU_IPV6, &info, mac, 0U, 0U);
            }
        }
    } else {
        /* 其它 ICMPv6 类型忽略。 */
    }
}

static void TcpIp_HandleIpv6(const uint8 *packet, uint16 len)
{
    uint16 payloadLen;
    uint8 nextHeader;
    const uint8 *src6;
    const uint8 *dst6;
    const uint8 *payload;
    uint16 offset;

    if ((len < TCPIP_IPV6_HEADER_LENGTH) || ((packet[0] >> 4U) != 6U)) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    payloadLen = TcpIp_ReadBe16(&packet[4]);
    if ((uint32)TCPIP_IPV6_HEADER_LENGTH + (uint32)payloadLen > (uint32)len) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    nextHeader = packet[6];
    src6 = &packet[8];
    dst6 = &packet[24];
    if ((TcpIp_IsLocal6(dst6) == FALSE) &&
        (TcpIp_IsMulticast6(dst6) == FALSE)) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    offset = TCPIP_IPV6_HEADER_LENGTH;
    while ((nextHeader == 0U) || (nextHeader == 43U) || (nextHeader == 60U)) {
        uint16 extLen;

        if ((uint16)(offset + 2U) > len) {
            ++TcpIp_Statistics.IpDropped;
            return;
        }
        extLen = (uint16)(((uint16)packet[offset + 1U] + 1U) * 8U);
        if ((uint16)(offset + extLen) > len) {
            ++TcpIp_Statistics.IpDropped;
            return;
        }
        nextHeader = packet[offset];
        offset = (uint16)(offset + extLen);
    }
    payload = &packet[offset];
    payloadLen = (uint16)(TCPIP_IPV6_HEADER_LENGTH + payloadLen - offset);
    ++TcpIp_Statistics.IpRx;
    ++TcpIp_Statistics.Ipv6Rx;
    if (nextHeader == TCPIP_ICMPV6_NEXT_HEADER) {
        TcpIp_HandleIcmpv6(src6, dst6, payload, payloadLen);
    } else if (nextHeader == TCPIP_IP_PROTO_UDP) {
        TcpIp_HandleUdp6(src6, dst6, payload, payloadLen);
    } else if (nextHeader == TCPIP_IP_PROTO_TCP) {
        TcpIp_HandleTcpEx(TCPIP_AF_INET6, 0UL, 0UL, src6, dst6,
                          payload, payloadLen);
    } else {
        /* 未支持的下一个头部类型。 */
    }
}

/*==============================================================================
 * UDP / ICMP
 *============================================================================*/
static void TcpIp_HandleUdp(uint32 srcIp, uint32 dstIp, const uint8 *data,
                            uint16 len)
{
    uint16 srcPort;
    uint16 dstPort;
    uint16 udpLen;
    uint16 checksum;
    uint16 payloadLen;
    uint8 i;
    TcpIp_SocketType *sock;
    TcpIp_SegmentType *seg;

    if (len < 8U) {
        return;
    }
    srcPort = TcpIp_ReadBe16(&data[0]);
    dstPort = TcpIp_ReadBe16(&data[2]);
    udpLen = TcpIp_ReadBe16(&data[4]);
    checksum = TcpIp_ReadBe16(&data[6]);
    if ((udpLen < 8U) || (udpLen > len)) {
        return;
    }
    if (checksum != 0U) {
        if (TcpIp_TransportChecksum(TCPIP_IP_PROTO_UDP, srcIp, dstIp, data,
                                    udpLen) != 0U) {
            return;
        }
    }
    payloadLen = (uint16)(udpLen - 8U);
    if (payloadLen > TCPIP_SOCKET_BUFFER_SIZE) {
        return;
    }

    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        sock = &TcpIp_Sockets[i];
        if ((sock->Used == FALSE) || (sock->Legacy == TRUE) ||
            (sock->Type != TCPIP_SOCK_UDP) || (sock->State !=
             TCPIP_SOCKET_STATE_OPEN)) {
            continue;
        }
        if ((sock->LocalPort != dstPort) ||
            ((sock->LocalAddr != 0UL) && (sock->LocalAddr != dstIp))) {
            continue;
        }
        if (sock->RxCount >= TCPIP_SOCKET_QUEUE_DEPTH) {
            return;
        }
        seg = &sock->RxQueue[sock->RxHead];
        TcpIp_CopyBytes(seg->Data, &data[8], payloadLen);
        seg->Length = payloadLen;
        seg->RemoteAddr = srcIp;
        seg->RemotePort = srcPort;
        memset(seg->RemoteAddr6, 0, sizeof(seg->RemoteAddr6));
        seg->Used = TRUE;
        sock->RxHead =
            (uint8)((sock->RxHead + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
        ++sock->RxCount;
        sock->RxBytes += (uint32)payloadLen;
        ++TcpIp_Statistics.UdpRx;
        TcpIp_Notify((TcpIp_SockIdType)i, TCPIP_EVENT_RX);
        return;
    }
}

static void TcpIp_HandleUdp6(const uint8 *srcIp6, const uint8 *dstIp6,
                             const uint8 *data, uint16 len)
{
    uint16 srcPort;
    uint16 dstPort;
    uint16 udpLen;
    uint16 checksum;
    uint16 payloadLen;
    uint8 i;
    TcpIp_SocketType *sock;
    TcpIp_SegmentType *seg;

    if ((len < 8U) || (TcpIp_IsMulticast6(dstIp6) != FALSE)) {
        return;
    }
    srcPort = TcpIp_ReadBe16(&data[0]);
    dstPort = TcpIp_ReadBe16(&data[2]);
    udpLen = TcpIp_ReadBe16(&data[4]);
    checksum = TcpIp_ReadBe16(&data[6]);
    if ((udpLen < 8U) || (udpLen > len) || (checksum == 0U)) {
        return;
    }
    if (TcpIp_TransportChecksum6(TCPIP_IP_PROTO_UDP, srcIp6, dstIp6, data,
                                 udpLen) != 0U) {
        return;
    }
    payloadLen = (uint16)(udpLen - 8U);
    if (payloadLen > TCPIP_SOCKET_BUFFER_SIZE) {
        return;
    }
    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        sock = &TcpIp_Sockets[i];
        if ((sock->Used == FALSE) || (sock->Legacy != FALSE) ||
            (sock->Domain != TCPIP_AF_INET6) ||
            (sock->Type != TCPIP_SOCK_UDP) ||
            (sock->State != TCPIP_SOCKET_STATE_OPEN)) {
            continue;
        }
        if ((sock->LocalPort != dstPort) ||
            ((TcpIp_IsZero6(sock->LocalAddr6) == FALSE) &&
             (memcmp(sock->LocalAddr6, dstIp6, 16U) != 0))) {
            continue;
        }
        if (sock->RxCount >= TCPIP_SOCKET_QUEUE_DEPTH) {
            return;
        }
        seg = &sock->RxQueue[sock->RxHead];
        TcpIp_CopyBytes(seg->Data, &data[8], payloadLen);
        seg->Length = payloadLen;
        seg->RemoteAddr = 0UL;
        seg->RemotePort = srcPort;
        memcpy(seg->RemoteAddr6, srcIp6, 16U);
        seg->Used = TRUE;
        sock->RxHead =
            (uint8)((sock->RxHead + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
        ++sock->RxCount;
        sock->RxBytes += (uint32)payloadLen;
        ++TcpIp_Statistics.UdpRx;
        TcpIp_Notify((TcpIp_SockIdType)i, TCPIP_EVENT_RX);
        return;
    }
}

static void TcpIp_HandleIcmp(uint32 srcIp, uint32 dstIp, const uint8 *data,
                             uint16 len)
{
    (void)dstIp;
    if ((len < 8U) || (data[0] != 8U) || (data[1] != 0U)) {
        return;
    }
    if (len > TCPIP_MTU) {
        return;
    }
    TcpIp_CopyBytes(TcpIp_IcmpBuffer, data, len);
    TcpIp_IcmpBuffer[0] = 0U;
    TcpIp_IcmpBuffer[1] = 0U;
    TcpIp_IcmpBuffer[2] = 0U;
    TcpIp_IcmpBuffer[3] = 0U;
    TcpIp_WriteBe16(&TcpIp_IcmpBuffer[2],
                    TcpIp_ChecksumFold(TcpIp_ChecksumAdd(0UL,
                                                         TcpIp_IcmpBuffer,
                                                         len)));
    (void)TcpIp_IpTransmit(srcIp, TCPIP_IP_PROTO_ICMP, TcpIp_IcmpBuffer, len);
    ++TcpIp_Statistics.IcmpEcho;
}

/*==============================================================================
 * TCP
 *============================================================================*/
static Std_ReturnType TcpIp_SendTcpSegment(TcpIp_SocketType *sock, uint8 flags,
                                           uint32 seq, uint32 ack,
                                           const uint8 *data, uint16 len)
{
    uint16 total;
    uint16 checksum;
    uint32 srcIp;

    if (len > TCPIP_SOCKET_BUFFER_SIZE) {
        return E_NOT_OK;
    }
    total = (uint16)(20U + len);
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[0], sock->LocalPort);
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[2], sock->RemotePort);
    TcpIp_WriteBe32(&TcpIp_TransportBuffer[4], seq);
    TcpIp_WriteBe32(&TcpIp_TransportBuffer[8], ack);
    TcpIp_TransportBuffer[12] = 0x50U;
    TcpIp_TransportBuffer[13] = flags;
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[14], 1024U);
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[16], 0U);
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[18], 0U);
    if (len > 0U) {
        TcpIp_CopyBytes(&TcpIp_TransportBuffer[20], data, len);
    }
    if (sock->Domain == TCPIP_AF_INET6) {
        const uint8 *src6 = (TcpIp_IsZero6(sock->LocalAddr6) == FALSE)
                                ? sock->LocalAddr6 : TcpIp_LocalIpv6;

        checksum = TcpIp_TransportChecksum6(TCPIP_IP_PROTO_TCP, src6,
                                            sock->RemoteAddr6,
                                            TcpIp_TransportBuffer, total);
        TcpIp_WriteBe16(&TcpIp_TransportBuffer[16], checksum);
        if ((flags & (TCPIP_TCP_SYN | TCPIP_TCP_FIN | TCPIP_TCP_PSH)) != 0U) {
            ++TcpIp_Statistics.TcpTx;
        }
        return TcpIp_IpTransmit6From(src6, sock->RemoteAddr6,
                                     TCPIP_IP_PROTO_TCP,
                                     TcpIp_TransportBuffer, total);
    }
    srcIp = (sock->LocalAddr != 0UL) ? sock->LocalAddr : TcpIp_LocalIp;
    checksum = TcpIp_TransportChecksum(TCPIP_IP_PROTO_TCP, srcIp,
                                       sock->RemoteAddr, TcpIp_TransportBuffer,
                                       total);
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[16], checksum);
    if ((flags & (TCPIP_TCP_SYN | TCPIP_TCP_FIN | TCPIP_TCP_PSH)) != 0U) {
        ++TcpIp_Statistics.TcpTx;
    }
    return TcpIp_IpTransmit(sock->RemoteAddr, TCPIP_IP_PROTO_TCP,
                            TcpIp_TransportBuffer, total);
}

static void TcpIp_CloseInternal(TcpIp_SockIdType sockId, boolean notify)
{
    TcpIp_SocketType *sock = &TcpIp_Sockets[sockId];

    if ((notify == TRUE) && (sock->State != TCPIP_SOCKET_STATE_CLOSED)) {
        TcpIp_NotifyClosed(sockId);
    }
    TcpIp_ResetQueues(sock);
    sock->State = TCPIP_SOCKET_STATE_CLOSED;
    sock->Used = FALSE;
    sock->Listening = FALSE;
    sock->TcpInFlight = FALSE;
    sock->TcpFinInFlight = FALSE;
    sock->ClosePending = FALSE;
    sock->RetransTimer = 0U;
    sock->RetransCount = 0U;
    sock->SynTimer = 0U;
    sock->FinWaitTimer = 0U;
}

static void TcpIp_SendFinPacket(TcpIp_SocketType *sock,
                                TcpIp_SocketStateType nextState)
{
    sock->TcpFinSeq = sock->SndNxt;
    sock->SndNxt++;
    sock->TcpFinInFlight = TRUE;
    sock->ClosePending = FALSE;
    sock->RetransTimer = 0U;
    sock->RetransCount = 0U;
    sock->State = nextState;
    if (nextState == TCPIP_SOCKET_STATE_FIN_WAIT_1) {
        sock->FinWaitTimer = 0U;
    }
    (void)TcpIp_SendTcpSegment(sock,
                               (uint8)(TCPIP_TCP_FIN | TCPIP_TCP_ACK),
                               sock->TcpFinSeq, sock->RcvNxt, NULL_PTR, 0U);
}

static void TcpIp_ServiceTcpTx(TcpIp_SockIdType sockId)
{
    TcpIp_SocketType *sock = &TcpIp_Sockets[sockId];
    TcpIp_SegmentType *seg;
    uint32 seq;

    if ((sock->Used == FALSE) ||
        (sock->State != TCPIP_SOCKET_STATE_ESTABLISHED) ||
        (sock->TcpInFlight == TRUE) || (sock->TxCount == 0U)) {
        return;
    }
    seg = &sock->TxQueue[sock->TxTail];
    if (seg->Used == FALSE) {
        return;
    }
    seq = sock->SndNxt;
    sock->TcpInFlight = TRUE;
    sock->RetransTimer = 0U;
    sock->RetransCount = 0U;
    sock->SndNxt += (uint32)seg->Length;
    if (TcpIp_SendTcpSegment(sock, (uint8)(TCPIP_TCP_PSH | TCPIP_TCP_ACK),
                             seq, sock->RcvNxt, seg->Data,
                             seg->Length) != E_OK) {
        sock->SndNxt = seq;
        sock->TcpInFlight = FALSE;
    }
}

static void TcpIp_RxPushData(TcpIp_SocketType *sock, const uint8 *data,
                             uint16 len, uint32 remoteAddr, uint16 remotePort,
                             const uint8 *remoteAddr6)
{
    uint16 offset = 0U;
    TcpIp_SegmentType *seg;

    while (offset < len) {
        uint16 chunk = (uint16)(len - offset);

        if (chunk > TCPIP_SOCKET_BUFFER_SIZE) {
            chunk = TCPIP_SOCKET_BUFFER_SIZE;
        }
        if (sock->RxCount >= TCPIP_SOCKET_QUEUE_DEPTH) {
            break;
        }
        seg = &sock->RxQueue[sock->RxHead];
        TcpIp_CopyBytes(seg->Data, &data[offset], chunk);
        seg->Length = chunk;
        seg->RemoteAddr = remoteAddr;
        seg->RemotePort = remotePort;
        if (remoteAddr6 != NULL_PTR) {
            memcpy(seg->RemoteAddr6, remoteAddr6, 16U);
        } else {
            memset(seg->RemoteAddr6, 0, sizeof(seg->RemoteAddr6));
        }
        seg->Used = TRUE;
        sock->RxHead =
            (uint8)((sock->RxHead + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
        ++sock->RxCount;
        sock->RxBytes += (uint32)chunk;
        offset = (uint16)(offset + chunk);
    }
}

static int TcpIp_AcceptQueuePush(TcpIp_SocketType *listener, uint8 childId)
{
    uint8 limit = listener->Backlog;

    if ((limit == 0U) || (limit > (uint8)BSW_CFG_TCPIP_MAX_BACKLOG)) {
        limit = (uint8)BSW_CFG_TCPIP_MAX_BACKLOG;
    }
    if (listener->AcceptCount >= limit) {
        return -1;
    }
    listener->AcceptQueue[listener->AcceptHead] = childId;
    listener->AcceptHead =
        (uint8)((listener->AcceptHead + 1U) %
                (uint8)BSW_CFG_TCPIP_MAX_BACKLOG);
    ++listener->AcceptCount;
    return 0;
}

static void TcpIp_HandleTcp(uint32 srcIp, uint32 dstIp, const uint8 *data,
                            uint16 len)
{
    TcpIp_HandleTcpEx(TCPIP_AF_INET, srcIp, dstIp, NULL_PTR, NULL_PTR, data,
                      len);
}

static void TcpIp_HandleTcpEx(TcpIp_DomainType domain, uint32 srcIp,
                              uint32 dstIp, const uint8 *srcIp6,
                              const uint8 *dstIp6, const uint8 *data,
                              uint16 len)
{
    uint16 srcPort;
    uint16 dstPort;
    uint32 seq;
    uint32 ack;
    uint8 flags;
    uint8 headerLen;
    uint16 dataLen;
    uint16 checksum;
    TcpIp_SocketType *sock = NULL_PTR;
    uint8 sockId = 0U;
    uint8 i;
    const uint8 *payload;
    boolean accepted;
    boolean isV6 = (domain == TCPIP_AF_INET6) ? TRUE : FALSE;

    if (len < 20U) {
        return;
    }
    headerLen = (uint8)((data[12] >> 4U) * 4U);
    if ((headerLen < 20U) || (headerLen > len)) {
        return;
    }
    if (isV6 != FALSE) {
        checksum = TcpIp_TransportChecksum6(TCPIP_IP_PROTO_TCP, srcIp6,
                                            dstIp6, data, len);
    } else {
        checksum = TcpIp_TransportChecksum(TCPIP_IP_PROTO_TCP, srcIp, dstIp,
                                           data, len);
    }
    if (checksum != 0U) {
        return;
    }
    srcPort = TcpIp_ReadBe16(&data[0]);
    dstPort = TcpIp_ReadBe16(&data[2]);
    seq = TcpIp_ReadBe32(&data[4]);
    ack = TcpIp_ReadBe32(&data[8]);
    flags = data[13];
    payload = &data[headerLen];
    dataLen = (uint16)(len - headerLen);
    ++TcpIp_Statistics.TcpRx;

    /* 优先匹配已连接套接字，其次匹配监听套接字。 */
    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        boolean addrMatch;
        boolean localMatch;

        sock = &TcpIp_Sockets[i];
        if (isV6 != FALSE) {
            addrMatch = (memcmp(sock->RemoteAddr6, srcIp6, 16U) == 0)
                            ? TRUE : FALSE;
            localMatch = ((TcpIp_IsZero6(sock->LocalAddr6) != FALSE) ||
                          (memcmp(sock->LocalAddr6, dstIp6, 16U) == 0))
                             ? TRUE : FALSE;
        } else {
            addrMatch = (sock->RemoteAddr == srcIp) ? TRUE : FALSE;
            localMatch = ((sock->LocalAddr == 0UL) ||
                          (sock->LocalAddr == dstIp)) ? TRUE : FALSE;
        }
        if ((sock->Used == TRUE) && (sock->Legacy == FALSE) &&
            (sock->Domain == domain) &&
            (sock->Type == TCPIP_SOCK_TCP) &&
            (sock->State != TCPIP_SOCKET_STATE_CLOSED) &&
            (sock->State != TCPIP_SOCKET_STATE_LISTEN) &&
            (sock->State != TCPIP_SOCKET_STATE_TIME_WAIT) &&
            (sock->LocalPort == dstPort) &&
            (sock->RemotePort == srcPort) &&
            (addrMatch != FALSE) && (localMatch != FALSE)) {
            sockId = i;
            break;
        }
        sock = NULL_PTR;
    }
    if (sock == NULL_PTR) {
        for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
            boolean localMatch;

            sock = &TcpIp_Sockets[i];
            if (isV6 != FALSE) {
                localMatch = ((TcpIp_IsZero6(sock->LocalAddr6) != FALSE) ||
                              (memcmp(sock->LocalAddr6, dstIp6, 16U) == 0))
                                 ? TRUE : FALSE;
            } else {
                localMatch = ((sock->LocalAddr == 0UL) ||
                              (sock->LocalAddr == dstIp)) ? TRUE : FALSE;
            }
            if ((sock->Used == TRUE) && (sock->Legacy == FALSE) &&
                (sock->Domain == domain) &&
                (sock->Type == TCPIP_SOCK_TCP) &&
                (sock->Listening != FALSE) &&
                (sock->State != TCPIP_SOCKET_STATE_CLOSED) &&
                (sock->LocalPort == dstPort) && (localMatch != FALSE)) {
                sockId = i;
                break;
            }
            sock = NULL_PTR;
        }
    }
    if (sock == NULL_PTR) {
        return;
    }

    if ((flags & TCPIP_TCP_RST) != 0U) {
        if (sock->State != TCPIP_SOCKET_STATE_LISTEN) {
            TcpIp_CloseInternal(sockId, TRUE);
        }
        return;
    }

    if (((flags & TCPIP_TCP_SYN) != 0U) &&
        ((flags & TCPIP_TCP_ACK) == 0U) &&
        (sock->Listening != FALSE)) {
        if (sock->State == TCPIP_SOCKET_STATE_LISTEN) {
            /* 兼容旧语义：首个连接直接落在监听套接字自身。 */
            sock->RemoteAddr = srcIp;
            sock->RemotePort = srcPort;
            if (isV6 != FALSE) {
                memcpy(sock->LocalAddr6, dstIp6, 16U);
                memcpy(sock->RemoteAddr6, srcIp6, 16U);
            }
            sock->RcvNxt = seq + 1UL;
            sock->SndUna = 0x10000000UL + ((uint32)sockId << 16U) +
                           (TcpIp_Tick & 0xFFFFUL);
            sock->SndNxt = sock->SndUna + 1UL;
            sock->State = TCPIP_SOCKET_STATE_SYN_RECEIVED;
            sock->CloseNotified = FALSE;
            sock->SynTimer = 0U;
            sock->RetransCount = 0U;
            sock->IsAccepted = FALSE;
            (void)TcpIp_SendTcpSegment(
                sock, (uint8)(TCPIP_TCP_SYN | TCPIP_TCP_ACK),
                sock->SndUna, sock->RcvNxt, NULL_PTR, 0U);
            return;
        }
        {
            TcpIp_SocketType *listener = sock;
            TcpIp_SocketType *child = NULL_PTR;
            uint8 childId = 0U;

            if (listener->AcceptCount >=
                ((listener->Backlog == 0U) ? 1U : listener->Backlog)) {
                ++TcpIp_Statistics.TcpRejected;
                return;
            }
            for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
                if ((TcpIp_Sockets[i].Used == FALSE) &&
                    (i != sockId)) {
                    child = &TcpIp_Sockets[i];
                    childId = i;
                    break;
                }
            }
            if (child == NULL_PTR) {
                ++TcpIp_Statistics.TcpRejected;
                return;
            }
            TcpIp_ResetSocket(child);
            child->Used = TRUE;
            child->Type = TCPIP_SOCK_TCP;
            child->Protocol = TCPIP_PROTOCOL_TCP;
            child->Domain = domain;
            child->IsAccepted = TRUE;
            child->ListenSock = sockId;
            child->LocalPort = listener->LocalPort;
            child->Callback = listener->Callback;
            if (isV6 != FALSE) {
                memcpy(child->LocalAddr6, dstIp6, 16U);
                memcpy(child->RemoteAddr6, srcIp6, 16U);
            } else {
                child->LocalAddr = dstIp;
                child->RemoteAddr = srcIp;
            }
            child->RemotePort = srcPort;
            child->RcvNxt = seq + 1UL;
            child->SndUna = 0x10000000UL + ((uint32)childId << 16U) +
                            (TcpIp_Tick & 0xFFFFUL);
            child->SndNxt = child->SndUna + 1UL;
            child->State = TCPIP_SOCKET_STATE_SYN_RECEIVED;
            child->CloseNotified = FALSE;
            child->SynTimer = 0U;
            child->RetransCount = 0U;
            (void)TcpIp_SendTcpSegment(
                child, (uint8)(TCPIP_TCP_SYN | TCPIP_TCP_ACK),
                child->SndUna, child->RcvNxt, NULL_PTR, 0U);
        }
        return;
    }
    if (sock->State == TCPIP_SOCKET_STATE_LISTEN) {
        return;
    }

    if (sock->State == TCPIP_SOCKET_STATE_SYN_SENT) {
        if (((flags & (TCPIP_TCP_SYN | TCPIP_TCP_ACK)) ==
             (TCPIP_TCP_SYN | TCPIP_TCP_ACK)) &&
            (ack == sock->SndNxt)) {
            sock->RcvNxt = seq + 1UL;
            sock->SndUna = ack;
            sock->State = TCPIP_SOCKET_STATE_ESTABLISHED;
            sock->CloseNotified = FALSE;
            (void)TcpIp_SendTcpSegment(sock, TCPIP_TCP_ACK, sock->SndNxt,
                                       sock->RcvNxt, NULL_PTR, 0U);
            TcpIp_Notify(sockId, TCPIP_EVENT_CONNECTED);
        }
        return;
    }

    if (sock->State == TCPIP_SOCKET_STATE_SYN_RECEIVED) {
        if (((flags & TCPIP_TCP_ACK) != 0U) && (ack == sock->SndNxt)) {
            sock->SndUna = ack;
            sock->State = TCPIP_SOCKET_STATE_ESTABLISHED;
            ++TcpIp_Statistics.TcpAccepted;
            if (sock->IsAccepted != FALSE) {
                TcpIp_SocketType *listener =
                    &TcpIp_Sockets[sock->ListenSock];
                if (TcpIp_AcceptQueuePush(listener, sockId) != 0) {
                    /* 队列满时仍保留连接，但不上送 accept 队列。 */
                }
            }
            TcpIp_Notify(sockId, TCPIP_EVENT_CONNECTED);
        } else {
            return;
        }
    }

    /* 处理 ACK：数据发送确认或 FIN 确认。 */
    if ((flags & TCPIP_TCP_ACK) != 0U) {
        if ((sock->TcpInFlight == TRUE) &&
            (sock->TcpFinInFlight == FALSE) &&
            (sock->TxCount > 0U) && (ack == sock->SndNxt)) {
            sock->TcpInFlight = FALSE;
            sock->RetransTimer = 0U;
            sock->RetransCount = 0U;
            sock->SndUna = ack;
            sock->TxTail =
                (uint8)((sock->TxTail + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
            --sock->TxCount;
        }
        if ((sock->TcpFinInFlight == TRUE) && (ack == sock->SndNxt)) {
            sock->TcpFinInFlight = FALSE;
            sock->SndUna = ack;
            if (sock->State == TCPIP_SOCKET_STATE_FIN_WAIT_1) {
                sock->State = TCPIP_SOCKET_STATE_FIN_WAIT_2;
                sock->FinWaitTimer = 0U;
            } else if (sock->State == TCPIP_SOCKET_STATE_LAST_ACK) {
                TcpIp_CloseInternal(sockId, TRUE);
                return;
            } else {
                /* 保持其他状态。 */
            }
        }
    }

    /* 处理数据载荷（先入队再回 ACK，避免回环递归覆盖）。 */
    if (dataLen > 0U) {
        accepted = FALSE;
        if ((sock->State == TCPIP_SOCKET_STATE_ESTABLISHED) ||
            (sock->State == TCPIP_SOCKET_STATE_CLOSE_WAIT) ||
            (sock->State == TCPIP_SOCKET_STATE_FIN_WAIT_1) ||
            (sock->State == TCPIP_SOCKET_STATE_FIN_WAIT_2)) {
            if (seq == sock->RcvNxt) {
                uint16 freeSlots = (uint16)(TCPIP_SOCKET_QUEUE_DEPTH -
                                            sock->RxCount);
                uint16 needed = (uint16)((dataLen +
                                          (TCPIP_SOCKET_BUFFER_SIZE - 1U)) /
                                         TCPIP_SOCKET_BUFFER_SIZE);
                if (needed <= freeSlots) {
                    TcpIp_RxPushData(sock, payload, dataLen, srcIp, srcPort,
                                     (isV6 != FALSE) ? srcIp6 : NULL_PTR);
                    sock->RcvNxt += (uint32)dataLen;
                    accepted = TRUE;
                }
            }
            (void)TcpIp_SendTcpSegment(sock, TCPIP_TCP_ACK, sock->SndNxt,
                                       sock->RcvNxt, NULL_PTR, 0U);
            if (accepted == TRUE) {
                TcpIp_Notify(sockId, TCPIP_EVENT_RX);
            }
        }
    }

    /* 处理 FIN。 */
    if ((flags & TCPIP_TCP_FIN) != 0U) {
        uint32 finSeq = seq + (uint32)dataLen;

        if (finSeq == sock->RcvNxt) {
            sock->RcvNxt = finSeq + 1UL;
            switch (sock->State) {
            case TCPIP_SOCKET_STATE_ESTABLISHED:
                sock->State = TCPIP_SOCKET_STATE_CLOSE_WAIT;
                sock->ClosePending = FALSE;
                (void)TcpIp_SendTcpSegment(sock, TCPIP_TCP_ACK, sock->SndNxt,
                                           sock->RcvNxt, NULL_PTR, 0U);
                TcpIp_NotifyClosed(sockId);
                break;
            case TCPIP_SOCKET_STATE_FIN_WAIT_1:
            case TCPIP_SOCKET_STATE_FIN_WAIT_2:
                sock->State = TCPIP_SOCKET_STATE_TIME_WAIT;
                sock->ClosePending = FALSE;
                sock->TimeWaitTimer = TCPIP_TIME_WAIT_CYCLES;
                (void)TcpIp_SendTcpSegment(sock, TCPIP_TCP_ACK, sock->SndNxt,
                                           sock->RcvNxt, NULL_PTR, 0U);
                TcpIp_NotifyClosed(sockId);
                break;
            case TCPIP_SOCKET_STATE_CLOSE_WAIT:
                (void)TcpIp_SendTcpSegment(sock, TCPIP_TCP_ACK, sock->SndNxt,
                                           sock->RcvNxt, NULL_PTR, 0U);
                break;
            default:
                break;
            }
        } else {
            (void)TcpIp_SendTcpSegment(sock, TCPIP_TCP_ACK, sock->SndNxt,
                                       sock->RcvNxt, NULL_PTR, 0U);
        }
    }

    if ((sock->Used == TRUE) &&
        (sock->State == TCPIP_SOCKET_STATE_ESTABLISHED)) {
        TcpIp_ServiceTcpTx(sockId);
    }
    if ((sock->Used == TRUE) && (sock->ClosePending == TRUE) &&
        (sock->TcpInFlight == FALSE) && (sock->TxCount == 0U)) {
        if (sock->State == TCPIP_SOCKET_STATE_ESTABLISHED) {
            TcpIp_SendFinPacket(sock, TCPIP_SOCKET_STATE_FIN_WAIT_1);
        } else if (sock->State == TCPIP_SOCKET_STATE_CLOSE_WAIT) {
            TcpIp_SendFinPacket(sock, TCPIP_SOCKET_STATE_LAST_ACK);
        } else {
            /* 保持当前状态。 */
        }
    }
}

/*==============================================================================
 * IPv4 接收/分片重组
 *============================================================================*/
static void TcpIp_ProcessIpPayload(uint8 protocol, uint32 srcIp, uint32 dstIp,
                                   const uint8 *payload, uint16 payloadLen)
{
    switch (protocol) {
    case TCPIP_IP_PROTO_UDP:
        TcpIp_HandleUdp(srcIp, dstIp, payload, payloadLen);
        break;
    case TCPIP_IP_PROTO_TCP:
        TcpIp_HandleTcp(srcIp, dstIp, payload, payloadLen);
        break;
    case TCPIP_IP_PROTO_ICMP:
        TcpIp_HandleIcmp(srcIp, dstIp, payload, payloadLen);
        break;
    default:
        break;
    }
}

static void TcpIp_HandleIpv4(const uint8 *packet, uint16 len)
{
    uint8 ihl;
    uint16 totalLen;
    uint16 headerLen;
    uint16 fragField;
    uint16 offset;
    uint16 payloadLen;
    boolean moreFragments;
    uint32 srcIp;
    uint32 dstIp;
    uint8 protocol;

    if (len < 20U) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    if ((packet[0] >> 4U) != 4U) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    ihl = (uint8)(packet[0] & 0x0FU);
    headerLen = (uint16)(ihl * 4U);
    if ((headerLen < 20U) || (headerLen > len)) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    totalLen = TcpIp_ReadBe16(&packet[2]);
    if ((totalLen < headerLen) || (totalLen > len)) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    if (TcpIp_ChecksumFold(TcpIp_ChecksumAdd(0UL, packet, headerLen)) != 0U) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    srcIp = TcpIp_ReadBe32(&packet[12]);
    dstIp = TcpIp_ReadBe32(&packet[16]);
    if ((dstIp != TcpIp_LocalIp) && (dstIp != TCPIP_BROADCAST_IP) &&
        (dstIp != TCPIP_IPV4(127U, 0U, 0U, 1U)) &&
        (TcpIp_IsBroadcast(dstIp) == FALSE) &&
        (TcpIp_IsMulticast(dstIp) == FALSE)) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    protocol = packet[9];
    payloadLen = (uint16)(totalLen - headerLen);
    fragField = TcpIp_ReadBe16(&packet[6]);
    offset = (uint16)((fragField & 0x1FFFU) * 8U);
    moreFragments = ((fragField & 0x2000U) != 0U) ? TRUE : FALSE;
    ++TcpIp_Statistics.IpRx;

    if ((offset == 0U) && (moreFragments == FALSE)) {
        TcpIp_ProcessIpPayload(protocol, srcIp, dstIp, &packet[headerLen],
                               payloadLen);
        return;
    }

    if (offset == 0U) {
        if (payloadLen > TCPIP_MTU) {
            ++TcpIp_Statistics.IpDropped;
            return;
        }
        TcpIp_FragActive = TRUE;
        TcpIp_FragId = TcpIp_ReadBe16(&packet[4]);
        TcpIp_FragSrc = srcIp;
        TcpIp_FragDst = dstIp;
        TcpIp_FragProtocol = protocol;
        TcpIp_FragExpected = payloadLen;
        TcpIp_FragReceived = payloadLen;
        TcpIp_CopyBytes(TcpIp_FragBuffer, &packet[headerLen], payloadLen);
        return;
    }

    if (TcpIp_FragActive == FALSE) {
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    if ((TcpIp_FragId != TcpIp_ReadBe16(&packet[4])) ||
        (TcpIp_FragSrc != srcIp) || (TcpIp_FragProtocol != protocol)) {
        TcpIp_FragActive = FALSE;
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    if ((offset != TcpIp_FragReceived) ||
        ((uint32)TcpIp_FragReceived + payloadLen > (uint32)TCPIP_MTU)) {
        TcpIp_FragActive = FALSE;
        ++TcpIp_Statistics.IpDropped;
        return;
    }
    TcpIp_CopyBytes(&TcpIp_FragBuffer[TcpIp_FragReceived],
                    &packet[headerLen], payloadLen);
    TcpIp_FragReceived = (uint16)(TcpIp_FragReceived + payloadLen);
    if (moreFragments == FALSE) {
        uint16 completeLen = TcpIp_FragReceived;
        uint8 completeProtocol = TcpIp_FragProtocol;
        uint32 completeSrc = TcpIp_FragSrc;
        uint32 completeDst = TcpIp_FragDst;

        TcpIp_FragActive = FALSE;
        if (completeLen > TCPIP_MTU) {
            ++TcpIp_Statistics.IpDropped;
            return;
        }
        TcpIp_ProcessIpPayload(completeProtocol, completeSrc, completeDst,
                               TcpIp_FragBuffer, completeLen);
    }
}

/*==============================================================================
 * 旧接口回环路径
 *============================================================================*/
static boolean TcpIp_ProcessLegacyTx(TcpIp_SocketType *socket, uint16 sockId)
{
    TcpIp_SegmentType *tx;
    TcpIp_SegmentType *rx;
    uint16 length;

    (void)sockId;
    if (socket->TxCount == 0U) {
        return FALSE;
    }
    tx = &socket->TxQueue[socket->TxTail];
    length = tx->Length;

#if (TCPIP_LOOPBACK_ENABLE != 0)
    if (socket->RxCount >= TCPIP_SOCKET_QUEUE_DEPTH) {
        return FALSE;
    }
    rx = &socket->RxQueue[socket->RxHead];
    TcpIp_CopyBytes(rx->Data, tx->Data, length);
    rx->Length = length;
    rx->RemoteAddr = (socket->LocalAddr != 0UL) ? socket->LocalAddr
                                                : TcpIp_LocalIp;
    rx->RemotePort = socket->LocalPort;
    rx->Used = TRUE;
    socket->RxHead =
        (uint8)((socket->RxHead + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
    ++socket->RxCount;
    socket->RxBytes += (uint32)length;
#else
    if (TcpIp_Hal_Transmit(sockId, tx->Data, length) != E_OK) {
        return FALSE;
    }
    socket->TxBytes += (uint32)length;
#endif

    tx->Used = FALSE;
    socket->TxTail =
        (uint8)((socket->TxTail + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
    --socket->TxCount;
    return TRUE;
}

/*==============================================================================
 * 公共 API
 *============================================================================*/
void TcpIp_Init(void)
{
    uint8 i;

    if (EthIf_IsInitialized() == FALSE) {
        EthIf_Init();
    }
    (void)EthIf_RegisterRxHandler(ETHIF_PDU_IPV4, TcpIp_RxIndication);
    (void)EthIf_RegisterRxHandler(ETHIF_PDU_ARP, TcpIp_RxIndication);
    (void)EthIf_RegisterRxHandler(ETHIF_PDU_IPV6, TcpIp_RxIndication);

    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        TcpIp_ResetSocket(&TcpIp_Sockets[i]);
    }
    for (i = 0U; i < TCPIP_ARP_CACHE_SIZE; ++i) {
        TcpIp_ArpCache[i].Valid = FALSE;
        TcpIp_ArpCache[i].Static = FALSE;
        TcpIp_ArpCache[i].Age = 0U;
        TcpIp_ArpCache[i].Ip = 0UL;
    }
    for (i = 0U; i < TCPIP_ARP_PENDING_COUNT; ++i) {
        TcpIp_ArpPending[i].Used = FALSE;
        TcpIp_ArpPending[i].Length = 0U;
        TcpIp_ArpPending[i].Age = 0U;
        TcpIp_ArpPending[i].NextHop = 0UL;
    }
    TcpIp_LocalIp = TCPIP_LOCAL_IP;
    TcpIp_Netmask = TCPIP_LOCAL_NETMASK;
    TcpIp_GatewayIp = TCPIP_GATEWAY_IP;
    {
        static const uint8 local6[TCPIP_IPV6_ADDR_LEN] =
            TCPIP_LOCAL_IPV6_DEFAULT;

        memcpy(TcpIp_LocalIpv6, local6, TCPIP_IPV6_ADDR_LEN);
    }
    TcpIp_Ipv6Prefix = 64U;
    TcpIp_Ipv6PendingUsed = FALSE;
    for (i = 0U; i < TCPIP_NDP_CACHE_SIZE; ++i) {
        TcpIp_NdpCache[i].Valid = FALSE;
        TcpIp_NdpCache[i].Static = FALSE;
        TcpIp_NdpCache[i].Age = 0U;
    }
    TcpIp_IpId = 0U;
    TcpIp_Tick = 0UL;
    TcpIp_FragActive = FALSE;
    (void)TcpIp_ResetStatistics();
    TcpIp_Initialized = TRUE;
}

void TcpIp_DeInit(void)
{
    uint8 i;

    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        TcpIp_ResetSocket(&TcpIp_Sockets[i]);
    }
    TcpIp_Initialized = FALSE;
}

void TcpIp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if ((TcpIp_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        return;
    }
    if (RxPduId == ETHIF_PDU_ARP) {
        TcpIp_HandleArp(PduInfoPtr->SduDataPtr, PduInfoPtr->SduLength);
    } else if (RxPduId == ETHIF_PDU_IPV4) {
        TcpIp_HandleIpv4(PduInfoPtr->SduDataPtr, PduInfoPtr->SduLength);
    } else if (RxPduId == ETHIF_PDU_IPV6) {
        TcpIp_HandleIpv6(PduInfoPtr->SduDataPtr, PduInfoPtr->SduLength);
    } else {
        /* 未支持 PDU 忽略。 */
    }
}

void TcpIp_MainFunction(void)
{
    uint8 i;
    TcpIp_SocketType *sock;

    if (TcpIp_Initialized == FALSE) {
        return;
    }
    ++TcpIp_Tick;

    for (i = 0U; i < TCPIP_ARP_CACHE_SIZE; ++i) {
        if ((TcpIp_ArpCache[i].Valid == TRUE) &&
            (TcpIp_ArpCache[i].Static == FALSE) &&
            (TcpIp_ArpCache[i].Ip != TcpIp_LocalIp)) {
            ++TcpIp_ArpCache[i].Age;
            if (TcpIp_ArpCache[i].Age >= TCPIP_ARP_AGING_CYCLES) {
                TcpIp_ArpCache[i].Valid = FALSE;
            }
        }
    }
    for (i = 0U; i < TCPIP_NDP_CACHE_SIZE; ++i) {
        if ((TcpIp_NdpCache[i].Valid != FALSE) &&
            (TcpIp_NdpCache[i].Static == FALSE)) {
            ++TcpIp_NdpCache[i].Age;
            if (TcpIp_NdpCache[i].Age >= TCPIP_ARP_AGING_CYCLES) {
                TcpIp_NdpCache[i].Valid = FALSE;
            }
        }
    }
    for (i = 0U; i < TCPIP_ARP_PENDING_COUNT; ++i) {
        if (TcpIp_ArpPending[i].Used == TRUE) {
            ++TcpIp_ArpPending[i].Age;
            if (TcpIp_ArpPending[i].Age >= TCPIP_ARP_PENDING_AGE) {
                TcpIp_ArpPending[i].Used = FALSE;
            }
        }
    }

    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        sock = &TcpIp_Sockets[i];
        if (sock->Used == FALSE) {
            continue;
        }
        if (sock->Legacy == TRUE) {
            if (sock->State == TCPIP_SOCKET_STATE_OPEN) {
                while (TcpIp_ProcessLegacyTx(sock, (uint16)i) == TRUE) {
                    /* 队列有限，背压时退出。 */
                }
            }
            continue;
        }
        if (sock->State == TCPIP_SOCKET_STATE_TIME_WAIT) {
            if (sock->TimeWaitTimer > 0U) {
                --sock->TimeWaitTimer;
            }
            if (sock->TimeWaitTimer == 0U) {
                TcpIp_CloseInternal(i, FALSE);
            }
            continue;
        }
        if (sock->Type != TCPIP_SOCK_TCP) {
            continue;
        }
        if (sock->State == TCPIP_SOCKET_STATE_SYN_SENT) {
            ++sock->SynTimer;
            if (sock->SynTimer >= TCPIP_TCP_RETRANS_CYCLES) {
                sock->SynTimer = 0U;
                if (sock->RetransCount < TCPIP_TCP_MAX_RETRANS) {
                    ++sock->RetransCount;
                    ++TcpIp_Statistics.TcpRetrans;
                    (void)TcpIp_SendTcpSegment(sock, TCPIP_TCP_SYN,
                                               sock->SndUna, 0UL,
                                               NULL_PTR, 0U);
                } else {
                    TcpIp_CloseInternal(i, TRUE);
                    continue;
                }
            }
        } else if (sock->State == TCPIP_SOCKET_STATE_SYN_RECEIVED) {
            ++sock->SynTimer;
            if (sock->SynTimer >= TCPIP_TCP_RETRANS_CYCLES) {
                sock->SynTimer = 0U;
                if (sock->RetransCount < TCPIP_TCP_MAX_RETRANS) {
                    ++sock->RetransCount;
                    ++TcpIp_Statistics.TcpRetrans;
                    (void)TcpIp_SendTcpSegment(sock,
                                               (uint8)(TCPIP_TCP_SYN |
                                                       TCPIP_TCP_ACK),
                                               sock->SndUna, sock->RcvNxt,
                                               NULL_PTR, 0U);
                } else {
                    TcpIp_CloseInternal(i, TRUE);
                    continue;
                }
            }
        } else if (sock->State == TCPIP_SOCKET_STATE_ESTABLISHED) {
            if (sock->TcpInFlight == TRUE) {
                ++sock->RetransTimer;
                if (sock->RetransTimer >= TCPIP_TCP_RETRANS_CYCLES) {
                    sock->RetransTimer = 0U;
                    if (sock->RetransCount < TCPIP_TCP_MAX_RETRANS) {
                        TcpIp_SegmentType *seg = &sock->TxQueue[sock->TxTail];
                        ++sock->RetransCount;
                        ++TcpIp_Statistics.TcpRetrans;
                        if (seg->Used == TRUE) {
                            (void)TcpIp_SendTcpSegment(
                                sock,
                                (uint8)(TCPIP_TCP_PSH | TCPIP_TCP_ACK),
                                sock->SndNxt - (uint32)seg->Length,
                                sock->RcvNxt, seg->Data, seg->Length);
                        }
                    } else {
                        TcpIp_CloseInternal(i, TRUE);
                        continue;
                    }
                }
            } else {
                TcpIp_ServiceTcpTx(i);
            }
            if ((sock->Used == TRUE) && (sock->ClosePending == TRUE) &&
                (sock->TcpInFlight == FALSE) && (sock->TxCount == 0U) &&
                (sock->State == TCPIP_SOCKET_STATE_ESTABLISHED)) {
                TcpIp_SendFinPacket(sock, TCPIP_SOCKET_STATE_FIN_WAIT_1);
            }
        } else if (sock->State == TCPIP_SOCKET_STATE_CLOSE_WAIT) {
            if ((sock->ClosePending == TRUE) && (sock->TcpInFlight == FALSE) &&
                (sock->TxCount == 0U)) {
                TcpIp_SendFinPacket(sock, TCPIP_SOCKET_STATE_LAST_ACK);
            }
        } else if (sock->State == TCPIP_SOCKET_STATE_FIN_WAIT_2) {
            ++sock->FinWaitTimer;
            if (sock->FinWaitTimer >= TCPIP_FIN_WAIT_2_LIMIT) {
                TcpIp_CloseInternal(i, TRUE);
                continue;
            }
        } else if ((sock->State == TCPIP_SOCKET_STATE_FIN_WAIT_1) ||
                   (sock->State == TCPIP_SOCKET_STATE_LAST_ACK)) {
            if (sock->TcpFinInFlight == TRUE) {
                ++sock->RetransTimer;
                if (sock->RetransTimer >= TCPIP_TCP_RETRANS_CYCLES) {
                    sock->RetransTimer = 0U;
                    if (sock->RetransCount < TCPIP_TCP_MAX_RETRANS) {
                        ++sock->RetransCount;
                        ++TcpIp_Statistics.TcpRetrans;
                        (void)TcpIp_SendTcpSegment(
                            sock, (uint8)(TCPIP_TCP_FIN | TCPIP_TCP_ACK),
                            sock->TcpFinSeq, sock->RcvNxt, NULL_PTR, 0U);
                    } else {
                        TcpIp_CloseInternal(i, TRUE);
                        continue;
                    }
                }
            }
        } else {
            /* 其他状态无需周期动作。 */
        }
    }
}

Std_ReturnType TcpIp_OpenSocket(uint16 *sockId, uint8 protocol, uint16 port)
{
    uint8 i;

    if (TcpIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_INIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (sockId == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_INIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((protocol != TCPIP_PROTOCOL_TCP) && (protocol != TCPIP_PROTOCOL_UDP)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_INIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (port == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_INIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        if ((TcpIp_Sockets[i].Used == FALSE) &&
            (TcpIp_Sockets[i].State == TCPIP_SOCKET_STATE_CLOSED)) {
            break;
        }
    }
    if (i >= TCPIP_NUM_SOCKETS) {
        return E_NOT_OK;
    }

    TcpIp_ResetSocket(&TcpIp_Sockets[i]);
    TcpIp_Sockets[i].Legacy = TRUE;
    TcpIp_Sockets[i].Used = TRUE;
    TcpIp_Sockets[i].Protocol = (TcpIp_ProtocolType)protocol;
    TcpIp_Sockets[i].Type = (protocol == TCPIP_PROTOCOL_TCP)
                                ? TCPIP_SOCK_TCP : TCPIP_SOCK_UDP;
    TcpIp_Sockets[i].LocalAddr = TcpIp_LocalIp;
    TcpIp_Sockets[i].LocalPort = port;
    TcpIp_Sockets[i].State = TCPIP_SOCKET_STATE_OPEN;
    *sockId = (uint16)i;
    return E_OK;
}

Std_ReturnType TcpIp_CloseSocket(uint16 sockId)
{
    TcpIp_SocketType *sock;

    if (TcpIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_DEINIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (sockId >= (uint16)TCPIP_NUM_SOCKETS) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_DEINIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    sock = &TcpIp_Sockets[sockId];
    if ((sock->Used == FALSE) &&
        (sock->State == TCPIP_SOCKET_STATE_CLOSED)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_DEINIT, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if ((sock->Legacy == FALSE) && (sock->Type == TCPIP_SOCK_TCP) &&
        ((sock->State == TCPIP_SOCKET_STATE_ESTABLISHED) ||
         (sock->State == TCPIP_SOCKET_STATE_CLOSE_WAIT) ||
         (sock->State == TCPIP_SOCKET_STATE_SYN_RECEIVED))) {
        return TcpIp_TcpClose(sockId);
    }
    TcpIp_ResetQueues(sock);
    sock->State = TCPIP_SOCKET_STATE_CLOSED;
    sock->Used = FALSE;
    sock->Listening = FALSE;
    sock->LocalPort = 0U;
    return E_OK;
}

Std_ReturnType TcpIp_Send(uint16 sockId, const uint8 *data, uint16 len)
{
    TcpIp_SocketType *sock;
    TcpIp_SegmentType *segment;

    if (TcpIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (sockId >= (uint16)TCPIP_NUM_SOCKETS) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    sock = &TcpIp_Sockets[sockId];
    if (sock->Used == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((len == 0U) || (len > TCPIP_SOCKET_BUFFER_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (sock->Legacy == FALSE) {
        if (sock->Type == TCPIP_SOCK_TCP) {
            return TcpIp_TcpTransmit(sockId, data, len);
        }
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (sock->State != TCPIP_SOCKET_STATE_OPEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (sock->TxCount >= TCPIP_SOCKET_QUEUE_DEPTH) {
        return E_NOT_OK;
    }
    segment = &sock->TxQueue[sock->TxHead];
    TcpIp_CopyBytes(segment->Data, data, len);
    segment->Length = len;
    segment->Used = TRUE;
    sock->TxHead = (uint8)((sock->TxHead + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
    ++sock->TxCount;
    return E_OK;
}

Std_ReturnType TcpIp_TcpTransmit(TcpIp_SockIdType sockId, const uint8 *pData,
                                 uint16 len)
{
    TcpIp_SocketType *sock;
    uint16 offset = 0U;
    uint16 freeSlots;
    uint16 needed;
    TcpIp_SegmentType *segment;

    if ((TcpIp_Initialized == FALSE) || (sockId >= (uint16)TCPIP_NUM_SOCKETS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    sock = &TcpIp_Sockets[sockId];
    if ((sock->Used == FALSE) || (sock->Type != TCPIP_SOCK_TCP) ||
        (sock->Legacy == TRUE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (pData == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (len == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if ((sock->State != TCPIP_SOCKET_STATE_ESTABLISHED) &&
        (sock->State != TCPIP_SOCKET_STATE_SYN_SENT)) {
        return E_NOT_OK;
    }
    needed = (uint16)((len + (TCPIP_SOCKET_BUFFER_SIZE - 1U)) /
                      TCPIP_SOCKET_BUFFER_SIZE);
    freeSlots = (uint16)(TCPIP_SOCKET_QUEUE_DEPTH - sock->TxCount);
    if (needed > freeSlots) {
        return E_NOT_OK;
    }
    while (offset < len) {
        uint16 chunk = (uint16)(len - offset);

        if (chunk > TCPIP_SOCKET_BUFFER_SIZE) {
            chunk = TCPIP_SOCKET_BUFFER_SIZE;
        }
        segment = &sock->TxQueue[sock->TxHead];
        TcpIp_CopyBytes(segment->Data, &pData[offset], chunk);
        segment->Length = chunk;
        segment->Used = TRUE;
        sock->TxHead =
            (uint8)((sock->TxHead + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
        ++sock->TxCount;
        offset = (uint16)(offset + chunk);
    }
    TcpIp_ServiceTcpTx(sockId);
    return E_OK;
}

Std_ReturnType TcpIp_ReceiveFrom(TcpIp_SockIdType sockId, uint8 *data,
                                 uint16 capacity, uint16 *received,
                                 TcpIp_SockAddrType *pRemoteAddr)
{
    TcpIp_SocketType *sock;
    TcpIp_SegmentType *segment;
    uint16 i;

    if (TcpIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((sockId >= (uint16)TCPIP_NUM_SOCKETS) || (data == NULL_PTR) ||
        (received == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *received = 0U;
    sock = &TcpIp_Sockets[sockId];
    if ((sock->Used == FALSE) && (sock->Legacy == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (sock->Legacy == TRUE && sock->State != TCPIP_SOCKET_STATE_OPEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (sock->RxCount == 0U) {
        return E_OK;
    }
    segment = &sock->RxQueue[sock->RxTail];
    if (segment->Length > capacity) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    for (i = 0U; i < segment->Length; ++i) {
        data[i] = segment->Data[i];
    }
    *received = segment->Length;
    if (pRemoteAddr != NULL_PTR) {
        pRemoteAddr->addr = segment->RemoteAddr;
        pRemoteAddr->port = segment->RemotePort;
        if (sock->Domain == TCPIP_AF_INET6) {
            memcpy(pRemoteAddr->addr6, segment->RemoteAddr6, 16U);
        } else {
            memset(pRemoteAddr->addr6, 0, sizeof(pRemoteAddr->addr6));
        }
    }
    segment->Used = FALSE;
    sock->RxTail = (uint8)((sock->RxTail + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
    --sock->RxCount;
    return E_OK;
}

Std_ReturnType TcpIp_Receive(uint16 sockId, uint8 *data, uint16 capacity,
                             uint16 *received)
{
    return TcpIp_ReceiveFrom(sockId, data, capacity, received, NULL_PTR);
}

TcpIp_SockIdType TcpIp_Socket(TcpIp_SockType type, uint8 domain)
{
    uint8 i;

    if ((TcpIp_Initialized == FALSE) ||
        ((domain != TCPIP_AF_INET) && (domain != TCPIP_AF_INET6))) {
        return TCPIP_INVALID_SOCKET;
    }
#if (BSW_CFG_TCPIP_IPV6_ENABLE != STD_ON)
    if (domain == TCPIP_AF_INET6) {
        return TCPIP_INVALID_SOCKET;
    }
#endif
    if ((type != TCPIP_SOCK_UDP) && (type != TCPIP_SOCK_TCP) &&
        (type != TCPIP_SOCK_RAW)) {
        return TCPIP_INVALID_SOCKET;
    }
    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        if (TcpIp_Sockets[i].Used == FALSE) {
            TcpIp_ResetSocket(&TcpIp_Sockets[i]);
            TcpIp_Sockets[i].Used = TRUE;
            TcpIp_Sockets[i].Domain = domain;
            TcpIp_Sockets[i].Type = type;
            TcpIp_Sockets[i].Protocol =
                (type == TCPIP_SOCK_TCP) ? TCPIP_PROTOCOL_TCP
                                         : TCPIP_PROTOCOL_UDP;
            return (TcpIp_SockIdType)i;
        }
    }
    return TCPIP_INVALID_SOCKET;
}

Std_ReturnType TcpIp_Bind(TcpIp_SockIdType sockId,
                          const TcpIp_SockAddrType *pAddr)
{
    TcpIp_SocketType *sock;

    if ((TcpIp_Initialized == FALSE) ||
        (sockId >= (uint16)TCPIP_NUM_SOCKETS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_INIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (pAddr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_INIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (pAddr->port == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_INIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    sock = &TcpIp_Sockets[sockId];
    if ((sock->Used == FALSE) || (sock->Legacy == TRUE) ||
        (sock->State != TCPIP_SOCKET_STATE_CLOSED)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_INIT, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (sock->Domain == TCPIP_AF_INET6) {
        if (TcpIp_IsZero6(pAddr->addr6) != FALSE) {
            memcpy(sock->LocalAddr6, TcpIp_LocalIpv6, 16U);
        } else {
            memcpy(sock->LocalAddr6, pAddr->addr6, 16U);
        }
        sock->LocalAddr = 0UL;
    } else {
        sock->LocalAddr = pAddr->addr;
    }
    sock->LocalPort = pAddr->port;
    sock->State = (sock->Type == TCPIP_SOCK_TCP)
                      ? TCPIP_SOCKET_STATE_BOUND
                      : TCPIP_SOCKET_STATE_OPEN;
    return E_OK;
}

Std_ReturnType TcpIp_SendTo(TcpIp_SockIdType sockId, const uint8 *pData,
                            uint16 len, const TcpIp_SockAddrType *pDestAddr)
{
    TcpIp_SocketType *sock;
    uint16 total;
    uint16 checksum;
    Std_ReturnType ret;

    if ((TcpIp_Initialized == FALSE) ||
        (sockId >= (uint16)TCPIP_NUM_SOCKETS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((pData == NULL_PTR) || (pDestAddr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    sock = &TcpIp_Sockets[sockId];
    if ((sock->Used == FALSE) || (sock->Legacy == TRUE) ||
        (sock->Type != TCPIP_SOCK_UDP) ||
        (sock->State != TCPIP_SOCKET_STATE_OPEN)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if ((len == 0U) || (len > (uint16)(TCPIP_MTU - 28U)) ||
        (pDestAddr->port == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    total = (uint16)(8U + len);
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[0], sock->LocalPort);
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[2], pDestAddr->port);
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[4], total);
    TcpIp_WriteBe16(&TcpIp_TransportBuffer[6], 0U);
    TcpIp_CopyBytes(&TcpIp_TransportBuffer[8], pData, len);
    if (sock->Domain == TCPIP_AF_INET6) {
        const uint8 *src6 = (TcpIp_IsZero6(sock->LocalAddr6) == FALSE)
                                ? sock->LocalAddr6 : TcpIp_LocalIpv6;

        checksum = TcpIp_TransportChecksum6(TCPIP_IP_PROTO_UDP, src6,
                                            pDestAddr->addr6,
                                            TcpIp_TransportBuffer, total);
        if (checksum == 0U) {
            checksum = 0xFFFFU;
        }
        TcpIp_WriteBe16(&TcpIp_TransportBuffer[6], checksum);
        ret = TcpIp_IpTransmit6From(src6, pDestAddr->addr6,
                                    TCPIP_IP_PROTO_UDP,
                                    TcpIp_TransportBuffer, total);
    } else {
        checksum = TcpIp_TransportChecksum(
            TCPIP_IP_PROTO_UDP,
            (sock->LocalAddr != 0UL) ? sock->LocalAddr : TcpIp_LocalIp,
            pDestAddr->addr, TcpIp_TransportBuffer, total);
        if (checksum == 0U) {
            checksum = 0xFFFFU;
        }
        TcpIp_WriteBe16(&TcpIp_TransportBuffer[6], checksum);
        ret = TcpIp_IpTransmit(pDestAddr->addr, TCPIP_IP_PROTO_UDP,
                               TcpIp_TransportBuffer, total);
    }
    if (ret == E_OK) {
        ++TcpIp_Statistics.UdpTx;
    }
    return ret;
}

Std_ReturnType TcpIp_Connect(TcpIp_SockIdType sockId,
                             const TcpIp_SockAddrType *pServerAddr)
{
    TcpIp_SocketType *sock;

    if ((TcpIp_Initialized == FALSE) ||
        (sockId >= (uint16)TCPIP_NUM_SOCKETS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (pServerAddr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    sock = &TcpIp_Sockets[sockId];
    if ((sock->Used == FALSE) || (sock->Legacy == TRUE) ||
        (sock->Type != TCPIP_SOCK_TCP)) {
        return E_NOT_OK;
    }
    if ((sock->State != TCPIP_SOCKET_STATE_BOUND) &&
        (sock->State != TCPIP_SOCKET_STATE_CLOSED)) {
        return E_NOT_OK;
    }
    if (pServerAddr->port == 0U) {
        return E_NOT_OK;
    }
    if (sock->LocalPort == 0U) {
        sock->LocalPort = (uint16)(49152U + (uint16)sockId);
        sock->LocalAddr = TcpIp_LocalIp;
    }
    if (sock->Domain == TCPIP_AF_INET6) {
        if (TcpIp_IsZero6(sock->LocalAddr6) != FALSE) {
            memcpy(sock->LocalAddr6, TcpIp_LocalIpv6, 16U);
        }
        memcpy(sock->RemoteAddr6, pServerAddr->addr6, 16U);
        sock->LocalAddr = 0UL;
        sock->RemoteAddr = 0UL;
    } else {
        sock->RemoteAddr = pServerAddr->addr;
    }
    sock->RemotePort = pServerAddr->port;
    sock->SndUna = 0x10000000UL + ((uint32)sockId << 16U) +
                   (TcpIp_Tick & 0xFFFFUL);
    sock->SndNxt = sock->SndUna + 1UL;
    sock->SndWnd = 1024UL;
    sock->RcvNxt = 0UL;
    sock->TcpInFlight = FALSE;
    sock->TcpFinInFlight = FALSE;
    sock->ClosePending = FALSE;
    sock->SynTimer = 0U;
    sock->RetransCount = 0U;
    sock->FinWaitTimer = 0U;
    sock->CloseNotified = FALSE;
    sock->State = TCPIP_SOCKET_STATE_SYN_SENT;
    return TcpIp_SendTcpSegment(sock, TCPIP_TCP_SYN, sock->SndUna, 0UL,
                                NULL_PTR, 0U);
}

Std_ReturnType TcpIp_TcpListen(TcpIp_SockIdType sockId)
{
    return TcpIp_TcpListenEx(sockId, (uint8)BSW_CFG_TCPIP_MAX_BACKLOG);
}

Std_ReturnType TcpIp_TcpListenEx(TcpIp_SockIdType sockId, uint8 backlog)
{
    TcpIp_SocketType *sock;

    if ((TcpIp_Initialized == FALSE) ||
        (sockId >= (uint16)TCPIP_NUM_SOCKETS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    sock = &TcpIp_Sockets[sockId];
    if ((sock->Used == FALSE) || (sock->Legacy == TRUE) ||
        (sock->Type != TCPIP_SOCK_TCP) ||
        (sock->State != TCPIP_SOCKET_STATE_BOUND)) {
        return E_NOT_OK;
    }
    if ((backlog == 0U) || (backlog > (uint8)BSW_CFG_TCPIP_MAX_BACKLOG)) {
        backlog = (uint8)BSW_CFG_TCPIP_MAX_BACKLOG;
    }
    sock->Backlog = backlog;
    sock->Listening = TRUE;
    sock->AcceptHead = 0U;
    sock->AcceptTail = 0U;
    sock->AcceptCount = 0U;
    sock->State = TCPIP_SOCKET_STATE_LISTEN;
    return E_OK;
}

Std_ReturnType TcpIp_TcpAccept(TcpIp_SockIdType listenSockId,
                               TcpIp_SockIdType *clientSockId,
                               TcpIp_SockAddrType *pRemoteAddr)
{
    TcpIp_SocketType *listener;
    TcpIp_SocketType *client;
    uint8 childId;

    if ((TcpIp_Initialized == FALSE) ||
        (listenSockId >= (uint16)TCPIP_NUM_SOCKETS) ||
        (clientSockId == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    listener = &TcpIp_Sockets[listenSockId];
    if ((listener->Used == FALSE) || (listener->Legacy == TRUE) ||
        (listener->Type != TCPIP_SOCK_TCP) ||
        (listener->Listening == FALSE)) {
        return E_NOT_OK;
    }
    if (listener->AcceptCount == 0U) {
        return E_NOT_OK;
    }
    while (listener->AcceptCount > 0U) {
        childId = listener->AcceptQueue[listener->AcceptTail];
        listener->AcceptTail =
            (uint8)((listener->AcceptTail + 1U) %
                    (uint8)BSW_CFG_TCPIP_MAX_BACKLOG);
        --listener->AcceptCount;
        client = &TcpIp_Sockets[childId];
        if ((client->Used != FALSE) &&
            (client->State == TCPIP_SOCKET_STATE_ESTABLISHED)) {
            *clientSockId = (TcpIp_SockIdType)childId;
            if (pRemoteAddr != NULL_PTR) {
                pRemoteAddr->addr = client->RemoteAddr;
                pRemoteAddr->port = client->RemotePort;
                if (client->Domain == TCPIP_AF_INET6) {
                    memcpy(pRemoteAddr->addr6, client->RemoteAddr6, 16U);
                } else {
                    memset(pRemoteAddr->addr6, 0,
                           sizeof(pRemoteAddr->addr6));
                }
            }
            return E_OK;
        }
    }
    return E_NOT_OK;
}

Std_ReturnType TcpIp_GetPendingConnections(TcpIp_SockIdType listenSockId,
                                           uint8 *count)
{
    if ((TcpIp_Initialized == FALSE) ||
        (listenSockId >= (uint16)TCPIP_NUM_SOCKETS) || (count == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *count = TcpIp_Sockets[listenSockId].AcceptCount;
    return E_OK;
}

Std_ReturnType TcpIp_TcpClose(TcpIp_SockIdType sockId)
{
    TcpIp_SocketType *sock;

    if ((TcpIp_Initialized == FALSE) ||
        (sockId >= (uint16)TCPIP_NUM_SOCKETS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_DEINIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    sock = &TcpIp_Sockets[sockId];
    if ((sock->Used == FALSE) || (sock->Legacy == TRUE) ||
        (sock->Type != TCPIP_SOCK_TCP)) {
        return E_NOT_OK;
    }
    sock->Listening = FALSE;
    if (sock->State == TCPIP_SOCKET_STATE_ESTABLISHED) {
        if ((sock->TxCount > 0U) || (sock->TcpInFlight == TRUE)) {
            sock->ClosePending = TRUE;
            return E_OK;
        }
        TcpIp_SendFinPacket(sock, TCPIP_SOCKET_STATE_FIN_WAIT_1);
        return E_OK;
    }
    if (sock->State == TCPIP_SOCKET_STATE_CLOSE_WAIT) {
        if ((sock->TxCount > 0U) || (sock->TcpInFlight == TRUE)) {
            sock->ClosePending = TRUE;
            return E_OK;
        }
        TcpIp_SendFinPacket(sock, TCPIP_SOCKET_STATE_LAST_ACK);
        return E_OK;
    }
    if ((sock->State == TCPIP_SOCKET_STATE_FIN_WAIT_1) ||
        (sock->State == TCPIP_SOCKET_STATE_FIN_WAIT_2) ||
        (sock->State == TCPIP_SOCKET_STATE_LAST_ACK) ||
        (sock->State == TCPIP_SOCKET_STATE_TIME_WAIT)) {
        return E_OK;
    }
    TcpIp_CloseInternal(sockId, FALSE);
    return E_OK;
}

Std_ReturnType TcpIp_GetSocketState(TcpIp_SockIdType sockId, uint8 *state)
{
    if ((sockId >= (uint16)TCPIP_NUM_SOCKETS) || (state == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *state = TcpIp_Sockets[sockId].State;
    return E_OK;
}

Std_ReturnType TcpIp_RegisterSocketCallback(TcpIp_SockIdType sockId,
                                            TcpIp_SocketCallbackType callback)
{
    if (sockId >= (uint16)TCPIP_NUM_SOCKETS) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    TcpIp_Sockets[sockId].Callback = callback;
    return E_OK;
}

Std_ReturnType TcpIp_AddStaticArpEntry(uint32 ipAddr, const uint8 *macAddr)
{
    if (macAddr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (ipAddr == 0UL) {
        return E_NOT_OK;
    }
    TcpIp_UpdateArpEntry(ipAddr, macAddr, TRUE);
    return E_OK;
}

Std_ReturnType TcpIp_SetLocalIpConfig(uint32 localIp, uint32 netmask,
                                      uint32 gatewayIp)
{
    if ((localIp == 0UL) || (netmask == 0UL)) {
        return E_NOT_OK;
    }
    TcpIp_LocalIp = localIp;
    TcpIp_Netmask = netmask;
    TcpIp_GatewayIp = gatewayIp;
    return E_OK;
}

Std_ReturnType TcpIp_GetLocalIpConfig(uint32 *localIp, uint32 *netmask,
                                      uint32 *gatewayIp)
{
    if ((localIp == NULL_PTR) || (netmask == NULL_PTR) ||
        (gatewayIp == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *localIp = TcpIp_LocalIp;
    *netmask = TcpIp_Netmask;
    *gatewayIp = TcpIp_GatewayIp;
    return E_OK;
}

Std_ReturnType TcpIp_SetLocalIpv6Config(const uint8 *localIp6, uint8 prefixLen)
{
    if ((localIp6 == NULL_PTR) || (prefixLen > 128U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (TcpIp_IsZero6(localIp6) != FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    memcpy(TcpIp_LocalIpv6, localIp6, 16U);
    TcpIp_Ipv6Prefix = prefixLen;
    return E_OK;
}

Std_ReturnType TcpIp_GetLocalIpv6Config(uint8 *localIp6, uint8 *prefixLen)
{
    if ((localIp6 == NULL_PTR) || (prefixLen == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    memcpy(localIp6, TcpIp_LocalIpv6, 16U);
    *prefixLen = TcpIp_Ipv6Prefix;
    return E_OK;
}

Std_ReturnType TcpIp_AddStaticNdpEntry(const uint8 *ip6, const uint8 *macAddr)
{
    if ((ip6 == NULL_PTR) || (macAddr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (TcpIp_IsZero6(ip6) != FALSE) {
        return E_NOT_OK;
    }
    TcpIp_UpdateNdpEntry(ip6, macAddr, TRUE);
    return E_OK;
}

boolean TcpIp_IsInitialized(void)
{
    return TcpIp_Initialized;
}

Std_ReturnType TcpIp_GetStatistics(TcpIp_StatisticsType *stats)
{
    if (stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = TcpIp_Statistics;
    return E_OK;
}

Std_ReturnType TcpIp_ResetStatistics(void)
{
    TcpIp_Statistics.ArpRequests = 0UL;
    TcpIp_Statistics.ArpReplies = 0UL;
    TcpIp_Statistics.ArpMisses = 0UL;
    TcpIp_Statistics.IpRx = 0UL;
    TcpIp_Statistics.IpDropped = 0UL;
    TcpIp_Statistics.UdpTx = 0UL;
    TcpIp_Statistics.UdpRx = 0UL;
    TcpIp_Statistics.TcpTx = 0UL;
    TcpIp_Statistics.TcpRx = 0UL;
    TcpIp_Statistics.TcpRetrans = 0UL;
    TcpIp_Statistics.IcmpEcho = 0UL;
    TcpIp_Statistics.TcpAccepted = 0UL;
    TcpIp_Statistics.TcpRejected = 0UL;
    TcpIp_Statistics.Ipv6Rx = 0UL;
    TcpIp_Statistics.NdpSent = 0UL;
    TcpIp_Statistics.NdpReceived = 0UL;
    TcpIp_Statistics.Icmpv6Echo = 0UL;
    return E_OK;
}

void TcpIp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_TCPIP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
