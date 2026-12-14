/**
 * @file    SoAd.c
 * @brief   SoAd 实现：PDU ↔ 套接字映射 + 轮询收发。
 */

#include "SoAd.h"
#include "TcpIp.h"
#include "PduR.h"
#include "Det.h"

/** @brief PDU 到套接字的静态配置。 */
typedef struct SoAd_PduRouteType_tag {
    uint8   Protocol;       /**< TCPIP_PROTOCOL_TCP / UDP。 */
    uint16  LocalPort;      /**< 本地端口。 */
} SoAd_PduRouteType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/*
 * PDU 分配：
 *   0..2 SOME/IP（UDP），3 DoIP（TCP），4..7 LdCom（UDP）。
 */
static const SoAd_PduRouteType SoAd_PduRoutes[SOAD_NUM_PDU] = {
    { 17U, 30490U },
    { 17U, 30500U },
    { 17U, 30501U },
    { 6U,  13400U },
    { 17U, 20000U },
    { 17U, 20001U },
    { 17U, 20002U },
    { 17U, 20003U }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint16 SoAd_SocketId[SOAD_NUM_PDU];
static uint8 SoAd_RxBuffer[SOAD_MAX_PAYLOAD];
static boolean SoAd_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  检查 PDU 是否绑定了有效套接字。
 */
static boolean SoAd_HasSocket(PduIdType pduId)
{
    return (SoAd_SocketId[pduId] != TCPIP_INVALID_SOCKET) ? TRUE : FALSE;
}

void SoAd_Init(void)
{
    PduIdType pduId;
    uint16 sockId;

    TcpIp_Init();

    for (pduId = 0U; pduId < SOAD_NUM_PDU; ++pduId) {
        SoAd_SocketId[pduId] = TCPIP_INVALID_SOCKET;
        sockId = TCPIP_INVALID_SOCKET;
        if (TcpIp_OpenSocket(&sockId, SoAd_PduRoutes[pduId].Protocol,
                             SoAd_PduRoutes[pduId].LocalPort) == E_OK) {
            SoAd_SocketId[pduId] = sockId;
        }
    }
    SoAd_Initialized = TRUE;
}

void SoAd_MainFunction(void)
{
    PduIdType pduId;
    PduInfoType info;
    uint16 received;
    uint8 burst;

    if (SoAd_Initialized == FALSE) {
        return;
    }

    for (pduId = 0U; pduId < SOAD_NUM_PDU; ++pduId) {
        if (SoAd_HasSocket(pduId) == FALSE) {
            continue;
        }
        burst = 0U;
        while (burst < SOAD_RX_BURST) {
            received = 0U;
            if (TcpIp_Receive(SoAd_SocketId[pduId], SoAd_RxBuffer,
                              SOAD_MAX_PAYLOAD, &received) != E_OK) {
                break;
            }
            if (received == 0U) {
                break;      /* 套接字无数据。 */
            }
            info.SduDataPtr = SoAd_RxBuffer;
            info.SduMetaDataPtr = NULL_PTR;
            info.SduLength = received;
            SoAd_RxIndication(pduId, &info);
            ++burst;
        }
    }
}

Std_ReturnType SoAd_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    if (SoAd_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (TxPduId >= SOAD_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((PduInfoPtr->SduLength == 0U) ||
        (PduInfoPtr->SduLength > SOAD_MAX_PAYLOAD)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (SoAd_HasSocket(TxPduId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_TRANSMIT, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }

    return TcpIp_Send(SoAd_SocketId[TxPduId], PduInfoPtr->SduDataPtr,
                      PduInfoPtr->SduLength);
}

void SoAd_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if (SoAd_Initialized == FALSE) {
        return;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (RxPduId >= SOAD_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_RX_INDICATION, BSW_E_PARAM_ID);
        return;
    }

    PduR_EthIfRxIndication(RxPduId, PduInfoPtr);
}

Std_ReturnType SoAd_GetSocketId(PduIdType pduId, uint16 *sockId)
{
    if (pduId >= SOAD_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (sockId == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *sockId = SoAd_SocketId[pduId];
    return E_OK;
}

void SoAd_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOAD, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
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
