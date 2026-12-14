/**
 * @file    PduR.c
 * @brief   PduR 实现：路由表 + TP 缓冲池。
 */

#include "PduR.h"
#include "Det.h"
#include "Com.h"
#include "CanIf.h"
#include "CanTp.h"
#include "LinIf.h"
#include "EthIf.h"
#include "Dcm.h"
#include "IpduM.h"
#include "SoAd.h"
#include "SecOC.h"

#define PDUR_NUM_ROUTES         ((PduIdType)14U)
#define PDUR_TP_BUFFER_COUNT    ((uint8)4U)
#define PDUR_TP_BUFFER_SIZE     ((PduLengthType)128U)

typedef struct PduR_TpBufferType_tag {
    uint8       data[PDUR_TP_BUFFER_SIZE];
    PduLengthType length;
    PduLengthType received;
    PduIdType   pduId;
    boolean     inUse;
} PduR_TpBufferType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/* 路由表：PDU ID 0..11，按源 PDU 唯一。 */
static const PduR_RouteType PduR_Routes[PDUR_NUM_ROUTES] = {
    /* Com → CanIf：常规周期/事件帧 */
    { 0U,  0U, PDUR_DEST_CANIF },
    { 1U,  1U, PDUR_DEST_CANIF },
    { 2U,  2U, PDUR_DEST_CANIF },
    { 3U,  3U, PDUR_DEST_CANIF },
    /* CanIf → Com：接收帧 */
    { 4U,  0U, PDUR_DEST_COM },
    { 5U,  1U, PDUR_DEST_COM },
    /* Dcm → CanTp：诊断请求/响应 */
    { 6U,  0U, PDUR_DEST_CANTP },
    /* CanTp → Dcm */
    { 7U,  0U, PDUR_DEST_DCM },
    /* SoAd → Com（以太网信号） */
    { 8U,  2U, PDUR_DEST_COM },
    /* Com → SoAd */
    { 9U,  0U, PDUR_DEST_SOAD },
    /* SecOC → CanIf：安全报文 */
    { 10U, 4U, PDUR_DEST_CANIF },
    /* CanIf → SecOC：安全接收 */
    { 11U, 0U, PDUR_DEST_SECOC },
    /* CanIf → CanTp：诊断接收 */
    { 12U, 1U, PDUR_DEST_CANTP },
    /* CanTp → Dcm：诊断重组完成后上送 */
    { 12U, 1U, PDUR_DEST_DCM }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static PduR_TpBufferType PduR_TpBuffers[PDUR_TP_BUFFER_COUNT];
static boolean PduR_RoutingEnabled[PDUR_NUM_ROUTES];
static boolean PduR_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/**
 * @brief  查找路由表项。
 */
static const PduR_RouteType *PduR_FindRoute(PduIdType srcPdu, PduR_DestType dest)
{
    PduIdType i;

    for (i = 0U; i < PDUR_NUM_ROUTES; ++i) {
        if ((PduR_Routes[i].srcPdu == srcPdu) && (PduR_Routes[i].dest == dest)) {
            return &PduR_Routes[i];
        }
    }
    return NULL_PTR;
}

/**
 * @brief  分配一个 TP 接收缓冲。
 */
static PduR_TpBufferType *PduR_AllocTpBuffer(PduIdType pduId)
{
    uint8 i;

    for (i = 0U; i < PDUR_TP_BUFFER_COUNT; ++i) {
        if (PduR_TpBuffers[i].inUse == FALSE) {
            PduR_TpBuffers[i].inUse = TRUE;
            PduR_TpBuffers[i].pduId = pduId;
            PduR_TpBuffers[i].length = 0U;
            PduR_TpBuffers[i].received = 0U;
            return &PduR_TpBuffers[i];
        }
    }
    return NULL_PTR;
}

/**
 * @brief  按 PDU 查找 TP 接收缓冲。
 */
static PduR_TpBufferType *PduR_GetTpBuffer(PduIdType pduId)
{
    uint8 i;

    for (i = 0U; i < PDUR_TP_BUFFER_COUNT; ++i) {
        if ((PduR_TpBuffers[i].inUse == TRUE) && (PduR_TpBuffers[i].pduId == pduId)) {
            return &PduR_TpBuffers[i];
        }
    }
    return NULL_PTR;
}

void PduR_Init(void)
{
    PduIdType i;

    for (i = 0U; i < PDUR_NUM_ROUTES; ++i) {
        PduR_RoutingEnabled[i] = TRUE;
    }
    for (i = 0U; i < PDUR_TP_BUFFER_COUNT; ++i) {
        PduR_TpBuffers[i].inUse = FALSE;
    }
    PduR_Initialized = TRUE;
}

void PduR_DeInit(void)
{
    PduR_Initialized = FALSE;
}

Std_ReturnType PduR_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    const PduR_RouteType *route;
    PduR_DestType dest = PDUR_DEST_NONE;

    if (PduR_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    /* 以 PDU 号为起点尝试所有下行目标。 */
    for (dest = PDUR_DEST_CANIF; dest <= PDUR_DEST_SECOC; ++dest) {
        route = PduR_FindRoute(TxPduId, dest);
        if (route != NULL_PTR) {
            break;
        }
    }

    if ((route == NULL_PTR) || (PduR_RoutingEnabled[TxPduId] == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    switch (route->dest) {
    case PDUR_DEST_CANIF:
        return CanIf_Transmit(route->destPdu, PduInfoPtr);
    case PDUR_DEST_LINIF:
        return LinIf_Transmit(route->destPdu, PduInfoPtr);
    case PDUR_DEST_ETHIF:
        return EthIf_Transmit(route->destPdu, PduInfoPtr);
    case PDUR_DEST_CANTP:
        return CanTp_Transmit(route->destPdu, PduInfoPtr);
    case PDUR_DEST_COM:
        Com_RxIndication(route->destPdu, PduInfoPtr);
        return E_OK;
    case PDUR_DEST_DCM:
        Dcm_RxIndication(route->destPdu, PduInfoPtr);
        return E_OK;
    case PDUR_DEST_SOAD:
        return SoAd_Transmit(route->destPdu, PduInfoPtr);
    case PDUR_DEST_SECOC:
        return SecOC_Transmit(route->destPdu, PduInfoPtr);
    case PDUR_DEST_IPDUM:
        return IpduM_Transmit(route->destPdu, PduInfoPtr);
    default:
        return E_NOT_OK;
    }
}

Std_ReturnType PduR_ComTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    return PduR_Transmit(TxPduId, PduInfoPtr);
}

Std_ReturnType PduR_DcmTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    return PduR_Transmit(TxPduId, PduInfoPtr);
}

Std_ReturnType PduR_SoAdTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    return PduR_Transmit(TxPduId, PduInfoPtr);
}

Std_ReturnType PduR_SecOCTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    return PduR_Transmit(TxPduId, PduInfoPtr);
}

BufReq_ReturnType PduR_CanTpStartOfReception(PduIdType id,
                                             const PduInfoType *info,
                                             PduLengthType TpSduLength,
                                             PduLengthType *bufferSizePtr)
{
    PduR_TpBufferType *buffer;

    (void)info;

    if ((bufferSizePtr == NULL_PTR) || (PduR_Initialized == FALSE)) {
        return BUFREQ_E_NOT_OK;
    }
    if (TpSduLength > PDUR_TP_BUFFER_SIZE) {
        return BUFREQ_E_OVFL;
    }

    buffer = PduR_AllocTpBuffer(id);
    if (buffer == NULL_PTR) {
        return BUFREQ_E_BUSY;
    }

    buffer->length = TpSduLength;
    *bufferSizePtr = PDUR_TP_BUFFER_SIZE;
    return BUFREQ_OK;
}

BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *bufferSizePtr)
{
    PduR_TpBufferType *buffer;
    PduLengthType i;

    if ((info == NULL_PTR) || (bufferSizePtr == NULL_PTR)) {
        return BUFREQ_E_NOT_OK;
    }

    buffer = PduR_GetTpBuffer(id);
    if (buffer == NULL_PTR) {
        return BUFREQ_E_NOT_OK;
    }

    for (i = 0U; (i < info->SduLength) && (buffer->received < buffer->length); ++i) {
        buffer->data[buffer->received] = info->SduDataPtr[i];
        ++buffer->received;
    }

    *bufferSizePtr = (PduLengthType)(PDUR_TP_BUFFER_SIZE - buffer->received);
    return (buffer->received >= buffer->length) ? BUFREQ_E_BUSY : BUFREQ_OK;
}

void PduR_CanTpRxIndication(PduIdType id, NotifResultType result)
{
    PduR_TpBufferType *buffer;
    const PduR_RouteType *route;
    PduInfoType info;

    buffer = PduR_GetTpBuffer(id);
    if (buffer == NULL_PTR) {
        return;
    }

    if (result == NTFRSLT_OK) {
        route = PduR_FindRoute(id, PDUR_DEST_DCM);
        if (route != NULL_PTR) {
            info.SduDataPtr = buffer->data;
            info.SduMetaDataPtr = NULL_PTR;
            info.SduLength = buffer->received;
            Dcm_RxIndication(route->destPdu, &info);
        }
    }

    buffer->inUse = FALSE;
}

BufReq_ReturnType PduR_CanTpCopyTxData(PduIdType id, const PduInfoType *info,
                                       const RetryInfoType *retry,
                                       PduLengthType *availableDataPtr)
{
    (void)id;
    (void)info;
    (void)retry;

    if (availableDataPtr == NULL_PTR) {
        return BUFREQ_E_NOT_OK;
    }
    *availableDataPtr = 0U;
    return BUFREQ_E_NOT_OK;
}

void PduR_CanTpTxConfirmation(PduIdType id, NotifResultType result)
{
    /* 诊断响应的确认由 Dcm 的 P2 定时器管理，这里不做跨模块确认。 */
    (void)id;
    (void)result;
}

void PduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    const PduR_RouteType *route;

    route = PduR_FindRoute(RxPduId, PDUR_DEST_COM);
    if (route != NULL_PTR) {
        Com_RxIndication(route->destPdu, PduInfoPtr);
        return;
    }

    route = PduR_FindRoute(RxPduId, PDUR_DEST_SECOC);
    if (route != NULL_PTR) {
        SecOC_RxIndication(route->destPdu, PduInfoPtr);
        return;
    }

    route = PduR_FindRoute(RxPduId, PDUR_DEST_CANTP);
    if (route != NULL_PTR) {
        CanTp_RxIndication(route->destPdu, PduInfoPtr);
        return;
    }

    route = PduR_FindRoute(RxPduId, PDUR_DEST_DCM);
    if (route != NULL_PTR) {
        Dcm_RxIndication(route->destPdu, PduInfoPtr);
    }
}

void PduR_CanIfTxConfirmation(PduIdType TxPduId, NotifResultType result)
{
    const PduR_RouteType *route = PduR_FindRoute(TxPduId, PDUR_DEST_CANIF);

    if (route != NULL_PTR) {
        Com_TxConfirmation(route->destPdu, (result == NTFRSLT_OK) ? E_OK : E_NOT_OK);
    }
}

void PduR_LinIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    const PduR_RouteType *route = PduR_FindRoute(RxPduId, PDUR_DEST_COM);

    if (route != NULL_PTR) {
        Com_RxIndication(route->destPdu, PduInfoPtr);
    }
}

void PduR_EthIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    const PduR_RouteType *route = PduR_FindRoute(RxPduId, PDUR_DEST_COM);

    if (route != NULL_PTR) {
        Com_RxIndication(route->destPdu, PduInfoPtr);
    }
}

Std_ReturnType PduR_EnableRouting(PduIdType srcPdu, boolean enable)
{
    if (srcPdu >= PDUR_NUM_ROUTES) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    PduR_RoutingEnabled[srcPdu] = enable;
    return E_OK;
}

void PduR_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_PDUR;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
