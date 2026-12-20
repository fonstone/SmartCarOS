/**
 * @file    PduR.c
 * @brief   PduR 实现：一源多目标路由 + 跨总线网关 + 上下行分发 + TP 缓冲池。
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
#include "CanNm.h"
#include "UdpNm.h"
#include "J1939Dcm.h"

/** @brief 路由方向。 */
#define PDUR_DIR_TX         ((uint8)0U)
#define PDUR_DIR_RX_BUS     ((uint8)1U)
#define PDUR_DIR_RX_UPPER   ((uint8)2U)

#define PDUR_TP_BUFFER_COUNT    ((uint8)4U)
#define PDUR_TP_BUFFER_SIZE     ((PduLengthType)256U)
#define PDUR_GATEWAY_BUFFER_SIZE ((uint16)1600U)

/** @brief 内部静态路由配置。 */
typedef struct PduR_RouteConfigType_tag {
    PduIdType     srcPdu;
    PduIdType     destPdu;
    PduR_DestType dest;
    uint8         direction;
    boolean       enableGw;
} PduR_RouteConfigType;

/** @brief 运行期源路由表（Init 由静态配置构建，零动态分配）。 */
typedef struct PduR_SrcRouteRuntimeType_tag {
    uint8         count;
    PduR_DestType target[PDUR_MAX_DEST_PER_SRC];
    PduIdType     destHandleId[PDUR_MAX_DEST_PER_SRC];
    uint8         direction[PDUR_MAX_DEST_PER_SRC];
    boolean       enableGw[PDUR_MAX_DEST_PER_SRC];
} PduR_SrcRouteRuntimeType;

/** @brief TP 缓冲。 */
typedef struct PduR_TpBufferType_tag {
    uint8         data[PDUR_TP_BUFFER_SIZE];
    PduLengthType length;
    PduLengthType received;
    PduLengthType txOffset;
    PduIdType     pduId;
    PduIdType     destId;
    boolean       inUse;
    boolean       isTx;
} PduR_TpBufferType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/*
 * 路由约定：
 *   PDU 0..3   Com → CanIf (TX)
 *   PDU 4..5   CanIf → Com (RX_BUS)
 *   PDU 6      Dcm → CanTp (TX)
 *   PDU 7      TP → Dcm 0 (RX_UPPER)
 *   PDU 8      SoAd → Com 2 (RX_BUS)
 *   PDU 9      Com → SoAd 0 (TX)
 *   PDU 10     SecOC → CanIf 4 (TX)
 *   PDU 11     CanIf → SecOC 0 (RX_BUS)
 *   PDU 12     CanIf → CanTp 1 (RX_BUS) 与 TP → Dcm 1 (RX_UPPER)
 *   PDU 13     多目标广播示例：CanIf 4 + CanIf 5 (TX)
 *   PDU 15     网关示例：CanIf RX → EthIf PDU 1 (RX_BUS + enableGw)
 */
static const PduR_RouteConfigType PduR_RouteConfigs[] = {
    { 0U,  0U, PDUR_DEST_CANIF, PDUR_DIR_TX,       FALSE },
    { 1U,  1U, PDUR_DEST_CANIF, PDUR_DIR_TX,       FALSE },
    { 2U,  2U, PDUR_DEST_CANIF, PDUR_DIR_TX,       FALSE },
    { 3U,  3U, PDUR_DEST_CANIF, PDUR_DIR_TX,       FALSE },
    { 4U,  0U, PDUR_DEST_COM,   PDUR_DIR_RX_BUS,   FALSE },
    { 5U,  1U, PDUR_DEST_COM,   PDUR_DIR_RX_BUS,   FALSE },
    { 6U,  0U, PDUR_DEST_CANTP, PDUR_DIR_TX,       FALSE },
    { 7U,  0U, PDUR_DEST_DCM,   PDUR_DIR_RX_UPPER, FALSE },
    { 8U,  2U, PDUR_DEST_COM,   PDUR_DIR_RX_BUS,   FALSE },
    { 9U,  0U, PDUR_DEST_SOAD,  PDUR_DIR_TX,       FALSE },
    { 10U, 4U, PDUR_DEST_CANIF, PDUR_DIR_TX,       FALSE },
    { 11U, 0U, PDUR_DEST_SECOC, PDUR_DIR_RX_BUS,   FALSE },
    { 12U, 1U, PDUR_DEST_CANTP, PDUR_DIR_RX_BUS,   FALSE },
    { 12U, 1U, PDUR_DEST_DCM,   PDUR_DIR_RX_UPPER, FALSE },
    { 13U, 4U, PDUR_DEST_CANIF, PDUR_DIR_TX,       FALSE },
    { 13U, 5U, PDUR_DEST_CANIF, PDUR_DIR_TX,       FALSE },
    { 15U, 1U, PDUR_DEST_ETHIF, PDUR_DIR_RX_BUS,   TRUE  },
    { 16U, 9U, PDUR_DEST_SOAD,  PDUR_DIR_TX,       FALSE },
    { 17U, 9U, PDUR_DEST_SOAD,  PDUR_DIR_TX,       FALSE },
    { 18U, 6U, PDUR_DEST_CANIF, PDUR_DIR_TX,       FALSE },
    { 19U, 7U, PDUR_DEST_CANIF, PDUR_DIR_TX,       FALSE }
};

#define PDUR_NUM_ROUTE_CONFIGS \
    ((uint16)(sizeof(PduR_RouteConfigs) / sizeof(PduR_RouteConfigs[0])))

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static PduR_SrcRouteRuntimeType PduR_SourceRoutes[BSW_CFG_PDUR_MAX_PDU];
static PduR_TpBufferType PduR_TpBuffers[PDUR_TP_BUFFER_COUNT];
static boolean PduR_RoutingEnabled[BSW_CFG_PDUR_MAX_PDU];
static PduR_OwnerType PduR_SourceOwners[BSW_CFG_PDUR_MAX_PDU];
static PduIdType PduR_SourceOwnerHandles[BSW_CFG_PDUR_MAX_PDU];
static PduR_StatisticsType PduR_Statistics;
static uint8 PduR_GatewayBuffer[PDUR_GATEWAY_BUFFER_SIZE];
static boolean PduR_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  判断目标是否为上层模块。
 */
static boolean PduR_IsUpperDest(PduR_DestType dest)
{
    return ((dest == PDUR_DEST_COM) || (dest == PDUR_DEST_DCM) ||
            (dest == PDUR_DEST_SECOC) || (dest == PDUR_DEST_IPDUM)) ? TRUE : FALSE;
}

/**
 * @brief  统计加一（防溢出回绕为 0 无实际风险，保留饱和语义）。
 */
static void PduR_Inc(uint32 *counter)
{
    if (*counter < 0xFFFFFFFFUL) {
        ++(*counter);
    }
}

/**
 * @brief  查找 TP 缓冲。
 */
static PduR_TpBufferType *PduR_FindTpBuffer(PduIdType id, boolean isTx)
{
    uint8 i;

    for (i = 0U; i < PDUR_TP_BUFFER_COUNT; ++i) {
        if ((PduR_TpBuffers[i].inUse == TRUE) &&
            (PduR_TpBuffers[i].isTx == isTx) &&
            ((PduR_TpBuffers[i].pduId == id) ||
             (PduR_TpBuffers[i].destId == id))) {
            return &PduR_TpBuffers[i];
        }
    }
    return NULL_PTR;
}

/**
 * @brief  分配 TP 缓冲，失败时复用同 id 缓冲。
 */
static PduR_TpBufferType *PduR_AllocTpBuffer(PduIdType id, boolean isTx)
{
    uint8 i;
    PduR_TpBufferType *old;

    old = PduR_FindTpBuffer(id, isTx);
    if (old != NULL_PTR) {
        old->inUse = FALSE;
    }
    for (i = 0U; i < PDUR_TP_BUFFER_COUNT; ++i) {
        if (PduR_TpBuffers[i].inUse == FALSE) {
            PduR_TpBuffers[i].inUse = TRUE;
            PduR_TpBuffers[i].isTx = isTx;
            PduR_TpBuffers[i].pduId = id;
            PduR_TpBuffers[i].destId = id;
            PduR_TpBuffers[i].length = 0U;
            PduR_TpBuffers[i].received = 0U;
            PduR_TpBuffers[i].txOffset = 0U;
            return &PduR_TpBuffers[i];
        }
    }
    return NULL_PTR;
}

/**
 * @brief  调用 TX 目标模块。
 */
static Std_ReturnType PduR_DispatchTx(PduR_DestType dest, PduIdType destPdu,
                                      const PduInfoType *PduInfoPtr)
{
    switch (dest) {
    case PDUR_DEST_CANIF:
        return CanIf_Transmit(destPdu, PduInfoPtr);
    case PDUR_DEST_LINIF:
        return LinIf_Transmit(destPdu, PduInfoPtr);
    case PDUR_DEST_ETHIF:
        return EthIf_Transmit(destPdu, PduInfoPtr);
    case PDUR_DEST_CANTP:
        return CanTp_Transmit(destPdu, PduInfoPtr);
    case PDUR_DEST_SOAD:
        return SoAd_Transmit(destPdu, PduInfoPtr);
    case PDUR_DEST_SECOC:
        return SecOC_Transmit(destPdu, PduInfoPtr);
    case PDUR_DEST_IPDUM:
        return IpduM_Transmit((IpduM_PduIdType)destPdu, PduInfoPtr);
    default:
        return E_NOT_OK;
    }
}

/**
 * @brief  调用上层接收目标模块。
 */
static boolean PduR_DispatchUpper(PduR_DestType dest, PduIdType destPdu,
                                  const PduInfoType *PduInfoPtr)
{
    switch (dest) {
    case PDUR_DEST_COM:
        Com_RxIndication(destPdu, PduInfoPtr);
        return TRUE;
    case PDUR_DEST_DCM:
        Dcm_RxIndication(destPdu, PduInfoPtr);
        return TRUE;
    case PDUR_DEST_SECOC:
        SecOC_RxIndication(destPdu, PduInfoPtr);
        return TRUE;
    case PDUR_DEST_IPDUM:
        IpduM_RxIndication(destPdu, PduInfoPtr);
        return TRUE;
    default:
        return FALSE;
    }
}

/**
 * @brief  跨总线网关转发（静态缓冲，成功后计数）。
 */
static void PduR_ForwardGateway(PduR_DestType dest, PduIdType destPdu,
                                const PduInfoType *PduInfoPtr)
{
    PduInfoType gwInfo;
    uint16 i;
    Std_ReturnType ret;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength > PDUR_GATEWAY_BUFFER_SIZE)) {
        return;
    }
    for (i = 0U; i < PduInfoPtr->SduLength; ++i) {
        PduR_GatewayBuffer[i] = PduInfoPtr->SduDataPtr[i];
    }
    gwInfo.SduDataPtr = PduR_GatewayBuffer;
    gwInfo.SduMetaDataPtr = NULL_PTR;
    gwInfo.SduLength = PduInfoPtr->SduLength;

    ret = PduR_DispatchTx(dest, destPdu, &gwInfo);
    if (ret == E_OK) {
        PduR_Inc(&PduR_Statistics.GwForwarded);
    } else {
        PduR_Inc(&PduR_Statistics.TxFailures);
    }
}

/**
 * @brief  分发总线接收指示（RX_BUS 路由 + 网关路由）。
 */
static void PduR_DispatchBusRx(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    const PduR_SrcRouteRuntimeType *route;
    uint8 i;

    if ((PduR_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (RxPduId >= (PduIdType)BSW_CFG_PDUR_MAX_PDU)) {
        return;
    }
    PduR_Inc(&PduR_Statistics.RxIndications);
    if (PduR_RoutingEnabled[RxPduId] == FALSE) {
        return;
    }

    route = &PduR_SourceRoutes[RxPduId];
    for (i = 0U; i < route->count; ++i) {
        if (route->direction[i] != PDUR_DIR_RX_BUS) {
            continue;
        }
        if (route->enableGw[i] == TRUE) {
            PduR_ForwardGateway(route->target[i], route->destHandleId[i],
                                PduInfoPtr);
            continue;
        }
        if (route->target[i] == PDUR_DEST_CANTP) {
            CanTp_RxIndication(route->destHandleId[i], PduInfoPtr);
            PduR_Inc(&PduR_Statistics.RxDelivered);
        } else if (PduR_DispatchUpper(route->target[i],
                                      route->destHandleId[i],
                                      PduInfoPtr) == TRUE) {
            PduR_Inc(&PduR_Statistics.RxDelivered);
        } else {
            /* 其余总线目标不走接收上层分发。 */
        }
    }
}

/**
 * @brief  将下层 TP 句柄映射回 PduR 源路由 PDU（兼容以源 ID 直接调用）。
 */
static PduIdType PduR_ResolveTpSource(PduIdType id, PduR_DestType lowerTarget)
{
    PduIdType src;
    uint8 i;

    if (id < (PduIdType)BSW_CFG_PDUR_MAX_PDU) {
        const PduR_SrcRouteRuntimeType *route = &PduR_SourceRoutes[id];

        for (i = 0U; i < route->count; ++i) {
            if (route->direction[i] == PDUR_DIR_RX_UPPER) {
                return id;
            }
        }
    }
    for (src = 0U; src < (PduIdType)BSW_CFG_PDUR_MAX_PDU; ++src) {
        const PduR_SrcRouteRuntimeType *route = &PduR_SourceRoutes[src];

        for (i = 0U; i < route->count; ++i) {
            if ((route->direction[i] == PDUR_DIR_RX_BUS) &&
                (route->target[i] == lowerTarget) &&
                (route->destHandleId[i] == id)) {
                return src;
            }
        }
    }
    return id;
}

static void PduR_DispatchConfirmation(PduIdType src, Std_ReturnType result)
{
    PduR_OwnerType owner;
    PduIdType handle;

    if (src >= (PduIdType)BSW_CFG_PDUR_MAX_PDU) {
        return;
    }
    owner = PduR_SourceOwners[src];
    handle = PduR_SourceOwnerHandles[src];
    switch (owner) {
    case PDUR_OWNER_DCM:
        Dcm_TxConfirmation((PduIdType)handle, result);
        break;
    case PDUR_OWNER_CANNM:
        CanNm_TxConfirmation((PduIdType)handle);
        break;
    case PDUR_OWNER_UDPNM:
        UdpNm_TxConfirmation((PduIdType)handle);
        break;
    case PDUR_OWNER_J1939DCM:
        J1939Dcm_TxConfirmation((PduIdType)handle, result);
        break;
    case PDUR_OWNER_COM:
    default:
        Com_TxConfirmation(src, result);
        break;
    }
}

/**
 * @brief  由下层确认句柄反查源路由并按源所有者分发确认。
 */
static void PduR_ConfirmUpperFromLower(PduR_DestType lowerTarget,
                                       PduIdType lowerId,
                                       Std_ReturnType result)
{
    PduIdType src;
    uint8 i;

    for (src = 0U; src < (PduIdType)BSW_CFG_PDUR_MAX_PDU; ++src) {
        const PduR_SrcRouteRuntimeType *route = &PduR_SourceRoutes[src];

        for (i = 0U; i < route->count; ++i) {
            if ((route->direction[i] == PDUR_DIR_TX) &&
                (route->target[i] == lowerTarget) &&
                (route->destHandleId[i] == lowerId)) {
                PduR_DispatchConfirmation(src, result);
                break;
            }
        }
    }
}

/**
 * @brief  TP 发送确认按源路由分发（兼容直接以源 PDU 调用）。
 */
static void PduR_ConfirmTpFromLower(PduR_DestType lowerTarget, PduIdType lowerId,
                                    Std_ReturnType result)
{
    PduIdType src;
    uint8 i;

    for (src = 0U; src < (PduIdType)BSW_CFG_PDUR_MAX_PDU; ++src) {
        const PduR_SrcRouteRuntimeType *route = &PduR_SourceRoutes[src];

        for (i = 0U; i < route->count; ++i) {
            if ((route->direction[i] == PDUR_DIR_TX) &&
                (route->target[i] == lowerTarget) &&
                ((route->destHandleId[i] == lowerId) || (src == lowerId))) {
                PduR_DispatchConfirmation(src, result);
                break;
            }
        }
    }
}

/**
 * @brief  从 TP 缓冲池向上层投递完整 PDU。
 */
static void PduR_DeliverTpRx(PduIdType id, PduR_TpBufferType *buffer)
{
    const PduR_SrcRouteRuntimeType *route;
    PduInfoType info;
    uint8 i;

    if (id >= (PduIdType)BSW_CFG_PDUR_MAX_PDU) {
        return;
    }
    route = &PduR_SourceRoutes[id];
    info.SduDataPtr = buffer->data;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = buffer->received;

    for (i = 0U; i < route->count; ++i) {
        if ((route->direction[i] == PDUR_DIR_RX_UPPER) &&
            (PduR_DispatchUpper(route->target[i], route->destHandleId[i],
                                &info) == TRUE)) {
            PduR_Inc(&PduR_Statistics.RxDelivered);
        }
    }
}

void PduR_Init(void)
{
    PduIdType i;
    uint16 r;
    uint8 slot;

    for (i = 0U; i < (PduIdType)BSW_CFG_PDUR_MAX_PDU; ++i) {
        PduR_SourceRoutes[i].count = 0U;
        PduR_RoutingEnabled[i] = TRUE;
        PduR_SourceOwners[i] = PDUR_OWNER_COM;
        PduR_SourceOwnerHandles[i] = i;
    }
    if ((PduIdType)BSW_CFG_PDUR_MAX_PDU > 6U) {
        PduR_SourceOwners[6] = PDUR_OWNER_DCM;
        PduR_SourceOwnerHandles[6] = 6U;
    }
    if ((PduIdType)BSW_CFG_PDUR_MAX_PDU > 17U) {
        PduR_SourceOwners[16] = PDUR_OWNER_UDPNM;
        PduR_SourceOwnerHandles[16] = 0U;
        PduR_SourceOwners[17] = PDUR_OWNER_UDPNM;
        PduR_SourceOwnerHandles[17] = 1U;
        PduR_SourceOwners[18] = PDUR_OWNER_CANNM;
        PduR_SourceOwnerHandles[18] = 0U;
        PduR_SourceOwners[19] = PDUR_OWNER_CANNM;
        PduR_SourceOwnerHandles[19] = 1U;
    }
    for (r = 0U; r < PDUR_NUM_ROUTE_CONFIGS; ++r) {
        const PduR_RouteConfigType *cfg = &PduR_RouteConfigs[r];
        PduR_SrcRouteRuntimeType *dst;

        if (cfg->srcPdu >= (PduIdType)BSW_CFG_PDUR_MAX_PDU) {
            continue;
        }
        dst = &PduR_SourceRoutes[cfg->srcPdu];
        slot = dst->count;
        if (slot >= PDUR_MAX_DEST_PER_SRC) {
            continue;
        }
        dst->target[slot] = cfg->dest;
        dst->destHandleId[slot] = cfg->destPdu;
        dst->direction[slot] = cfg->direction;
        dst->enableGw[slot] = cfg->enableGw;
        dst->count = (uint8)(slot + 1U);
    }
    for (i = 0U; i < (PduIdType)PDUR_TP_BUFFER_COUNT; ++i) {
        PduR_TpBuffers[i].inUse = FALSE;
        PduR_TpBuffers[i].isTx = FALSE;
        PduR_TpBuffers[i].length = 0U;
        PduR_TpBuffers[i].received = 0U;
        PduR_TpBuffers[i].txOffset = 0U;
    }
    PduR_ResetStatistics();
    PduR_Initialized = TRUE;
}

void PduR_DeInit(void)
{
    PduR_Initialized = FALSE;
}

boolean PduR_IsInitialized(void)
{
    return PduR_Initialized;
}

Std_ReturnType PduR_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    const PduR_SrcRouteRuntimeType *route;
    uint8 i;
    Std_ReturnType result = E_OK;
    boolean found = FALSE;

    if (PduR_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((PduInfoPtr == NULL_PTR) ||
        ((PduInfoPtr->SduDataPtr == NULL_PTR) &&
         (PduInfoPtr->SduLength > 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (TxPduId >= (PduIdType)BSW_CFG_PDUR_MAX_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    PduR_Inc(&PduR_Statistics.TxRequests);
    if (PduR_RoutingEnabled[TxPduId] == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_TRANSMIT, BSW_E_PARAM_STATE);
        PduR_Inc(&PduR_Statistics.TxFailures);
        return E_NOT_OK;
    }

    route = &PduR_SourceRoutes[TxPduId];
    for (i = 0U; i < route->count; ++i) {
        Std_ReturnType ret;

        if (route->direction[i] != PDUR_DIR_TX) {
            continue;
        }
        found = TRUE;
        PduR_Inc(&PduR_Statistics.TxRouteCount);
        ret = PduR_DispatchTx(route->target[i], route->destHandleId[i],
                              PduInfoPtr);
        if (ret != E_OK) {
            result = E_NOT_OK;
            PduR_Inc(&PduR_Statistics.TxFailures);
        }
    }

    if (found == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        PduR_Inc(&PduR_Statistics.TxFailures);
        return E_NOT_OK;
    }
    return result;
}

/**
 * @brief  缓存 TP 发送数据供 CanTp/SoAd 分片拷贝（缓冲池满时静默跳过）。
 */
static void PduR_StoreTpTx(PduIdType srcId, const PduInfoType *PduInfoPtr)
{
    PduR_TpBufferType *buffer;
    PduLengthType i;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength > PDUR_TP_BUFFER_SIZE)) {
        return;
    }
    buffer = PduR_AllocTpBuffer(srcId, TRUE);
    if (buffer == NULL_PTR) {
        return;
    }
    for (i = 0U; i < PduInfoPtr->SduLength; ++i) {
        buffer->data[i] = PduInfoPtr->SduDataPtr[i];
    }
    buffer->length = PduInfoPtr->SduLength;
    buffer->received = 0U;
    buffer->txOffset = 0U;
    buffer->pduId = srcId;
    buffer->destId = srcId;
}

Std_ReturnType PduR_ComTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    return PduR_Transmit(TxPduId, PduInfoPtr);
}

Std_ReturnType PduR_DcmTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    Std_ReturnType ret;

    PduR_StoreTpTx(TxPduId, PduInfoPtr);
    ret = PduR_Transmit(TxPduId, PduInfoPtr);
    if (ret != E_OK) {
        PduR_CanTpTxConfirmation(TxPduId, NTFRSLT_E_NOT_OK);
    }
    return ret;
}

Std_ReturnType PduR_SoAdTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    return PduR_Transmit(TxPduId, PduInfoPtr);
}

Std_ReturnType PduR_SecOCTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    return PduR_Transmit(TxPduId, PduInfoPtr);
}

void PduR_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    const PduR_SrcRouteRuntimeType *route;
    uint8 i;

    if ((PduR_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (RxPduId >= (PduIdType)BSW_CFG_PDUR_MAX_PDU)) {
        return;
    }
    PduR_Inc(&PduR_Statistics.RxIndications);
    if (PduR_RoutingEnabled[RxPduId] == FALSE) {
        return;
    }

    route = &PduR_SourceRoutes[RxPduId];
    for (i = 0U; i < route->count; ++i) {
        if ((route->direction[i] == PDUR_DIR_RX_BUS) &&
            (route->enableGw[i] == TRUE)) {
            PduR_ForwardGateway(route->target[i], route->destHandleId[i],
                                PduInfoPtr);
            continue;
        }
        if ((PduR_IsUpperDest(route->target[i]) == TRUE) &&
            (PduR_DispatchUpper(route->target[i], route->destHandleId[i],
                                PduInfoPtr) == TRUE)) {
            PduR_Inc(&PduR_Statistics.RxDelivered);
        }
    }
}

static void PduR_DispatchTpRxResult(PduIdType id, NotifResultType result)
{
    PduR_TpBufferType *buffer;

    buffer = PduR_FindTpBuffer(id, FALSE);
    if (buffer == NULL_PTR) {
        if (result == NTFRSLT_OK) {
            PduR_Inc(&PduR_Statistics.TpRxDropped);
        }
        return;
    }
    if ((result == NTFRSLT_OK) && (PduR_RoutingEnabled[id] == TRUE)) {
        PduR_DeliverTpRx(id, buffer);
        PduR_Inc(&PduR_Statistics.TpRxOk);
    } else if (result == NTFRSLT_OK) {
        PduR_Inc(&PduR_Statistics.TpRxDropped);
    } else {
        PduR_Inc(&PduR_Statistics.TpRxDropped);
    }
    buffer->inUse = FALSE;
}

static BufReq_ReturnType PduR_TpStartOfReception(PduIdType id,
                                                 PduLengthType TpSduLength,
                                                 PduLengthType *bufferSizePtr)
{
    PduR_TpBufferType *buffer;

    if ((bufferSizePtr == NULL_PTR) || (PduR_Initialized == FALSE)) {
        return BUFREQ_E_NOT_OK;
    }
    if ((id >= (PduIdType)BSW_CFG_PDUR_MAX_PDU) ||
        (TpSduLength > PDUR_TP_BUFFER_SIZE)) {
        return BUFREQ_E_OVFL;
    }
    buffer = PduR_AllocTpBuffer(id, FALSE);
    if (buffer == NULL_PTR) {
        return BUFREQ_E_BUSY;
    }
    buffer->length = TpSduLength;
    buffer->received = 0U;
    *bufferSizePtr = (PduLengthType)(PDUR_TP_BUFFER_SIZE - buffer->received);
    return BUFREQ_OK;
}

static BufReq_ReturnType PduR_TpCopyRxData(PduIdType id,
                                           const PduInfoType *info,
                                           PduLengthType *bufferSizePtr)
{
    PduR_TpBufferType *buffer;
    PduLengthType i;
    PduLengthType remaining;

    if ((info == NULL_PTR) || (info->SduDataPtr == NULL_PTR) ||
        (bufferSizePtr == NULL_PTR)) {
        return BUFREQ_E_NOT_OK;
    }
    buffer = PduR_FindTpBuffer(id, FALSE);
    if (buffer == NULL_PTR) {
        return BUFREQ_E_NOT_OK;
    }
    remaining = (PduLengthType)(PDUR_TP_BUFFER_SIZE - buffer->received);
    if (info->SduLength > remaining) {
        return BUFREQ_E_OVFL;
    }
    for (i = 0U; i < info->SduLength; ++i) {
        if (buffer->received < PDUR_TP_BUFFER_SIZE) {
            buffer->data[buffer->received] = info->SduDataPtr[i];
            ++buffer->received;
        }
    }
    *bufferSizePtr = (PduLengthType)(PDUR_TP_BUFFER_SIZE - buffer->received);
    return BUFREQ_OK;
}

static BufReq_ReturnType PduR_TpCopyTxData(PduIdType id,
                                           const PduInfoType *info,
                                           const RetryInfoType *retry,
                                           PduLengthType *availableDataPtr)
{
    PduR_TpBufferType *buffer;

    if (availableDataPtr == NULL_PTR) {
        return BUFREQ_E_NOT_OK;
    }
    buffer = PduR_FindTpBuffer(id, TRUE);
    if (buffer == NULL_PTR) {
        *availableDataPtr = 0U;
        return BUFREQ_E_NOT_OK;
    }
    if ((retry != NULL_PTR) &&
        (retry->TpDataState == TP_DATARETRY)) {
        if (retry->TxTpDataCnt <= buffer->txOffset) {
            buffer->txOffset = (PduLengthType)(buffer->txOffset -
                                               retry->TxTpDataCnt);
        } else {
            buffer->txOffset = 0U;
        }
    }
    if ((info != NULL_PTR) && (info->SduDataPtr != NULL_PTR)) {
        PduInfoType *mutableInfo = (PduInfoType *)info;
        PduLengthType remaining = (buffer->txOffset < buffer->length)
                                      ? (PduLengthType)(buffer->length -
                                                        buffer->txOffset)
                                      : 0U;
        PduLengthType toCopy = (info->SduLength < remaining)
                                   ? info->SduLength : remaining;
        PduLengthType i;

        for (i = 0U; i < toCopy; ++i) {
            mutableInfo->SduDataPtr[i] = buffer->data[buffer->txOffset + i];
        }
        buffer->txOffset = (PduLengthType)(buffer->txOffset + toCopy);
    }
    *availableDataPtr = (buffer->txOffset < buffer->length)
                            ? (PduLengthType)(buffer->length - buffer->txOffset)
                            : 0U;
    return BUFREQ_OK;
}

BufReq_ReturnType PduR_CanTpStartOfReception(PduIdType id,
                                             const PduInfoType *info,
                                             PduLengthType TpSduLength,
                                             PduLengthType *bufferSizePtr)
{
    (void)info;
    return PduR_TpStartOfReception(PduR_ResolveTpSource(id, PDUR_DEST_CANTP),
                                   TpSduLength, bufferSizePtr);
}

BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *bufferSizePtr)
{
    return PduR_TpCopyRxData(PduR_ResolveTpSource(id, PDUR_DEST_CANTP),
                             info, bufferSizePtr);
}

void PduR_CanTpRxIndication(PduIdType id, NotifResultType result)
{
    PduR_DispatchTpRxResult(PduR_ResolveTpSource(id, PDUR_DEST_CANTP),
                            result);
}

BufReq_ReturnType PduR_CanTpCopyTxData(PduIdType id, const PduInfoType *info,
                                       const RetryInfoType *retry,
                                       PduLengthType *availableDataPtr)
{
    return PduR_TpCopyTxData(id, info, retry, availableDataPtr);
}

void PduR_CanTpTxConfirmation(PduIdType id, NotifResultType result)
{
    PduR_TpBufferType *buffer;
    uint8 i;
    Std_ReturnType status;

    status = (result == NTFRSLT_OK) ? E_OK : E_NOT_OK;
    for (i = 0U; i < PDUR_TP_BUFFER_COUNT; ++i) {
        buffer = &PduR_TpBuffers[i];
        if ((buffer->inUse == TRUE) && (buffer->isTx == TRUE) &&
            ((buffer->pduId == id) || (buffer->destId == id))) {
            buffer->inUse = FALSE;
        }
    }
    PduR_ConfirmTpFromLower(PDUR_DEST_CANTP, id, status);
}

BufReq_ReturnType PduR_SoAdStartOfReception(PduIdType id,
                                            const PduInfoType *info,
                                            PduLengthType TpSduLength,
                                            PduLengthType *bufferSizePtr)
{
    (void)info;
    return PduR_TpStartOfReception(PduR_ResolveTpSource(id, PDUR_DEST_SOAD),
                                   TpSduLength, bufferSizePtr);
}

BufReq_ReturnType PduR_SoAdCopyRxData(PduIdType id, const PduInfoType *info,
                                      PduLengthType *bufferSizePtr)
{
    return PduR_TpCopyRxData(PduR_ResolveTpSource(id, PDUR_DEST_SOAD), info,
                             bufferSizePtr);
}

void PduR_SoAdTpRxIndication(PduIdType id, NotifResultType result)
{
    PduR_DispatchTpRxResult(PduR_ResolveTpSource(id, PDUR_DEST_SOAD), result);
}

BufReq_ReturnType PduR_SoAdCopyTxData(PduIdType id, const PduInfoType *info,
                                      const RetryInfoType *retry,
                                      PduLengthType *availableDataPtr)
{
    return PduR_TpCopyTxData(id, info, retry, availableDataPtr);
}

void PduR_SoAdTpTxConfirmation(PduIdType id, NotifResultType result)
{
    PduR_TpBufferType *buffer;
    uint8 i;
    Std_ReturnType status;

    status = (result == NTFRSLT_OK) ? E_OK : E_NOT_OK;
    for (i = 0U; i < PDUR_TP_BUFFER_COUNT; ++i) {
        buffer = &PduR_TpBuffers[i];
        if ((buffer->inUse == TRUE) && (buffer->isTx == TRUE) &&
            ((buffer->pduId == id) || (buffer->destId == id))) {
            buffer->inUse = FALSE;
        }
    }
    PduR_ConfirmTpFromLower(PDUR_DEST_SOAD, id, status);
}

void PduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    PduR_DispatchBusRx(RxPduId, PduInfoPtr);
}

void PduR_CanIfTxConfirmation(PduIdType TxPduId, NotifResultType result)
{
    if (PduR_Initialized == FALSE) {
        return;
    }
    PduR_ConfirmUpperFromLower(PDUR_DEST_CANIF, TxPduId,
                               (result == NTFRSLT_OK) ? E_OK : E_NOT_OK);
}

void PduR_LinIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    PduR_DispatchBusRx(RxPduId, PduInfoPtr);
}

void PduR_LinIfTxConfirmation(PduIdType TxPduId, NotifResultType result)
{
    if (PduR_Initialized == FALSE) {
        return;
    }
    PduR_ConfirmUpperFromLower(PDUR_DEST_LINIF, TxPduId,
                               (result == NTFRSLT_OK) ? E_OK : E_NOT_OK);
}

void PduR_EthIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    PduR_DispatchBusRx(RxPduId, PduInfoPtr);
}

void PduR_EthIfTxConfirmation(PduIdType TxPduId)
{
    if (PduR_Initialized == FALSE) {
        return;
    }
    PduR_ConfirmUpperFromLower(PDUR_DEST_ETHIF, TxPduId, E_OK);
}

void PduR_SoAdRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    PduR_DispatchBusRx(RxPduId, PduInfoPtr);
}

void PduR_SoAdTxConfirmation(PduIdType TxPduId)
{
    if (PduR_Initialized == FALSE) {
        return;
    }
    PduR_ConfirmUpperFromLower(PDUR_DEST_SOAD, TxPduId, E_OK);
}

Std_ReturnType PduR_EnableRouting(PduIdType srcPdu, boolean enable)
{
    if (srcPdu >= (PduIdType)BSW_CFG_PDUR_MAX_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    PduR_RoutingEnabled[srcPdu] = enable;
    return E_OK;
}

Std_ReturnType PduR_SetSourceOwner(PduIdType srcPdu, PduR_OwnerType owner,
                                   PduIdType ownerPduId)
{
    if (srcPdu >= (PduIdType)BSW_CFG_PDUR_MAX_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((owner != PDUR_OWNER_COM) && (owner != PDUR_OWNER_DCM) &&
        (owner != PDUR_OWNER_CANNM) && (owner != PDUR_OWNER_UDPNM) &&
        (owner != PDUR_OWNER_J1939DCM) && (owner != PDUR_OWNER_NONE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    PduR_SourceOwners[srcPdu] = owner;
    PduR_SourceOwnerHandles[srcPdu] = ownerPduId;
    return E_OK;
}

Std_ReturnType PduR_GetSourceOwner(PduIdType srcPdu, PduR_OwnerType *owner,
                                   PduIdType *ownerPduId)
{
    if (srcPdu >= (PduIdType)BSW_CFG_PDUR_MAX_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((owner == NULL_PTR) || (ownerPduId == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *owner = PduR_SourceOwners[srcPdu];
    *ownerPduId = PduR_SourceOwnerHandles[srcPdu];
    return E_OK;
}

Std_ReturnType PduR_GetSourceRoute(PduIdType srcPdu,
                                   PduR_SourceRouteType *route)
{
    const PduR_SrcRouteRuntimeType *src;
    uint8 i;

    if (srcPdu >= (PduIdType)BSW_CFG_PDUR_MAX_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (route == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    src = &PduR_SourceRoutes[srcPdu];
    route->destCount = src->count;
    for (i = 0U; i < PDUR_MAX_DEST_PER_SRC; ++i) {
        if (i < src->count) {
            route->entry[i].target = src->target[i];
            route->entry[i].destHandleId = src->destHandleId[i];
            route->entry[i].enableGw = src->enableGw[i];
        } else {
            route->entry[i].target = PDUR_DEST_NONE;
            route->entry[i].destHandleId = 0U;
            route->entry[i].enableGw = FALSE;
        }
    }
    return E_OK;
}

Std_ReturnType PduR_GetStatistics(PduR_StatisticsType *stats)
{
    if (stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = PduR_Statistics;
    return E_OK;
}

void PduR_ResetStatistics(void)
{
    PduR_Statistics.TxRequests = 0UL;
    PduR_Statistics.TxRouteCount = 0UL;
    PduR_Statistics.TxFailures = 0UL;
    PduR_Statistics.RxIndications = 0UL;
    PduR_Statistics.RxDelivered = 0UL;
    PduR_Statistics.GwForwarded = 0UL;
    PduR_Statistics.TpRxOk = 0UL;
    PduR_Statistics.TpRxDropped = 0UL;
}

void PduR_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_PDUR, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_PDUR;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
