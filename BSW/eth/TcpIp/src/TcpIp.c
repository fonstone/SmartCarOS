/**
 * @file    TcpIp.c
 * @brief   TcpIp 实现：套接字表 + 4×256 字节收发队列 + 主机回环。
 */

#include "TcpIp.h"
#include "Det.h"

#if defined(__GNUC__)
#define TCPIP_WEAK  __attribute__((weak))
#else
#define TCPIP_WEAK
#endif

/** @brief 队列中的一个报文段。 */
typedef struct TcpIp_SegmentType_tag {
    uint8   Data[TCPIP_SOCKET_BUFFER_SIZE];
    uint16  Length;
    boolean Used;
} TcpIp_SegmentType;

/** @brief 套接字控制块。 */
typedef struct TcpIp_SocketType_tag {
    TcpIp_ProtocolType      Protocol;
    TcpIp_SocketStateType   State;
    uint16                  LocalPort;
    TcpIp_SegmentType       TxQueue[TCPIP_SOCKET_QUEUE_DEPTH];
    uint8                   TxHead;
    uint8                   TxTail;
    uint8                   TxCount;
    TcpIp_SegmentType       RxQueue[TCPIP_SOCKET_QUEUE_DEPTH];
    uint8                   RxHead;
    uint8                   RxTail;
    uint8                   RxCount;
    uint32                  TxBytes;
    uint32                  RxBytes;
} TcpIp_SocketType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static TcpIp_SocketType TcpIp_Sockets[TCPIP_NUM_SOCKETS];
static boolean TcpIp_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

TCPIP_WEAK Std_ReturnType TcpIp_Hal_Transmit(uint16 sockId, const uint8 *data,
                                             uint16 len)
{
    (void)sockId;
    (void)data;
    (void)len;
    return E_OK;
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

/**
 * @brief  检查套接字是否可用。
 */
static boolean TcpIp_IsOpen(uint16 sockId)
{
    if (sockId >= (uint16)TCPIP_NUM_SOCKETS) {
        return FALSE;
    }
    return (TcpIp_Sockets[sockId].State == TCPIP_SOCKET_STATE_OPEN) ? TRUE : FALSE;
}

/**
 * @brief  处理发送队首：回环到接收队列或交给 HAL。
 * @return TRUE 表示队首已处理（可继续下一段）。
 */
static boolean TcpIp_ProcessTxHead(TcpIp_SocketType *socket, uint16 sockId)
{
    TcpIp_SegmentType *tx;
    uint16 length;
    uint16 i;

    (void)sockId;

    if (socket->TxCount == 0U) {
        return FALSE;
    }
    tx = &socket->TxQueue[socket->TxTail];
    length = tx->Length;

#if (TCPIP_LOOPBACK_ENABLE != 0)
    {
        TcpIp_SegmentType *rx;

        if (socket->RxCount >= TCPIP_SOCKET_QUEUE_DEPTH) {
            return FALSE;   /* 接收队列满：背压，下周期重试。 */
        }
        rx = &socket->RxQueue[socket->RxHead];
        for (i = 0U; i < length; ++i) {
            rx->Data[i] = tx->Data[i];
        }
        rx->Length = length;
        rx->Used = TRUE;
        socket->RxHead = (uint8)((socket->RxHead + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
        ++socket->RxCount;
        socket->RxBytes += (uint32)length;
    }
#else
    if (TcpIp_Hal_Transmit(sockId, tx->Data, length) != E_OK) {
        return FALSE;
    }
    socket->TxBytes += (uint32)length;
#endif

    tx->Used = FALSE;
    socket->TxTail = (uint8)((socket->TxTail + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
    --socket->TxCount;
    return TRUE;
}

void TcpIp_Init(void)
{
    uint8 i;

    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        TcpIp_Sockets[i].Protocol = TCPIP_PROTOCOL_UDP;
        TcpIp_Sockets[i].State = TCPIP_SOCKET_STATE_CLOSED;
        TcpIp_Sockets[i].LocalPort = 0U;
        TcpIp_Sockets[i].TxBytes = 0UL;
        TcpIp_Sockets[i].RxBytes = 0UL;
        TcpIp_ResetQueues(&TcpIp_Sockets[i]);
    }
    TcpIp_Initialized = TRUE;
}

void TcpIp_MainFunction(void)
{
    uint8 i;

    if (TcpIp_Initialized == FALSE) {
        return;
    }

    for (i = 0U; i < TCPIP_NUM_SOCKETS; ++i) {
        if (TcpIp_Sockets[i].State != TCPIP_SOCKET_STATE_OPEN) {
            continue;
        }
        while (TcpIp_ProcessTxHead(&TcpIp_Sockets[i], (uint16)i) == TRUE) {
            /* 队列有限，循环会在空或背压时退出。 */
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
        if (TcpIp_Sockets[i].State == TCPIP_SOCKET_STATE_CLOSED) {
            break;
        }
    }
    if (i >= TCPIP_NUM_SOCKETS) {
        return E_NOT_OK;    /* 套接字耗尽。 */
    }

    TcpIp_ResetQueues(&TcpIp_Sockets[i]);
    TcpIp_Sockets[i].Protocol = (TcpIp_ProtocolType)protocol;
    TcpIp_Sockets[i].LocalPort = port;
    TcpIp_Sockets[i].State = TCPIP_SOCKET_STATE_OPEN;
    TcpIp_Sockets[i].TxBytes = 0UL;
    TcpIp_Sockets[i].RxBytes = 0UL;
    *sockId = (uint16)i;
    return E_OK;
}

Std_ReturnType TcpIp_CloseSocket(uint16 sockId)
{
    if (TcpIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_DEINIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (sockId >= (uint16)TCPIP_NUM_SOCKETS) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_DEINIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (TcpIp_Sockets[sockId].State != TCPIP_SOCKET_STATE_OPEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_DEINIT, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }

    TcpIp_ResetQueues(&TcpIp_Sockets[sockId]);
    TcpIp_Sockets[sockId].State = TCPIP_SOCKET_STATE_CLOSED;
    TcpIp_Sockets[sockId].LocalPort = 0U;
    return E_OK;
}

Std_ReturnType TcpIp_Send(uint16 sockId, const uint8 *data, uint16 len)
{
    TcpIp_SocketType *socket;
    TcpIp_SegmentType *segment;
    uint16 i;

    if (TcpIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (sockId >= (uint16)TCPIP_NUM_SOCKETS) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (TcpIp_IsOpen(sockId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((len == 0U) || (len > TCPIP_SOCKET_BUFFER_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    socket = &TcpIp_Sockets[sockId];
    if (socket->TxCount >= TCPIP_SOCKET_QUEUE_DEPTH) {
        return E_NOT_OK;    /* 发送队列满：背压。 */
    }

    segment = &socket->TxQueue[socket->TxHead];
    for (i = 0U; i < len; ++i) {
        segment->Data[i] = data[i];
    }
    segment->Length = len;
    segment->Used = TRUE;
    socket->TxHead = (uint8)((socket->TxHead + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
    ++socket->TxCount;
    return E_OK;
}

Std_ReturnType TcpIp_Receive(uint16 sockId, uint8 *data, uint16 capacity,
                             uint16 *received)
{
    TcpIp_SocketType *socket;
    TcpIp_SegmentType *segment;
    uint16 i;

    if (TcpIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((sockId >= (uint16)TCPIP_NUM_SOCKETS) || (data == NULL_PTR) ||
        (received == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    *received = 0U;
    if (TcpIp_IsOpen(sockId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }

    socket = &TcpIp_Sockets[sockId];
    if (socket->RxCount == 0U) {
        return E_OK;    /* 暂无数据。 */
    }

    segment = &socket->RxQueue[socket->RxTail];
    if (segment->Length > capacity) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_RECEIVE, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    for (i = 0U; i < segment->Length; ++i) {
        data[i] = segment->Data[i];
    }
    *received = segment->Length;
    segment->Used = FALSE;
    socket->RxTail = (uint8)((socket->RxTail + 1U) % TCPIP_SOCKET_QUEUE_DEPTH);
    --socket->RxCount;
    return E_OK;
}

void TcpIp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TCPIP, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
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
