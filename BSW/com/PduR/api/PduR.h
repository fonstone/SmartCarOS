/**
 * @file    PduR.h
 * @brief   SmartCarOs PDU 路由器（PDU Router）。
 *
 * 作为通信栈枢纽：按路由表把上行/下行 PDU 分发到 Com、CanIf、CanTp、
 * Dcm、SoAd 等模块；支持单源多目标、跨总线网关、上层路由与 TP 静态缓冲池。
 */

#ifndef PDUR_H
#define PDUR_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 路由目标。 */
typedef uint8 PduR_DestType;
#define PDUR_DEST_NONE          ((PduR_DestType)0U)
#define PDUR_DEST_CANIF         ((PduR_DestType)1U)
#define PDUR_DEST_LINIF         ((PduR_DestType)2U)
#define PDUR_DEST_ETHIF         ((PduR_DestType)3U)
#define PDUR_DEST_CANTP         ((PduR_DestType)4U)
#define PDUR_DEST_COM           ((PduR_DestType)5U)
#define PDUR_DEST_DCM           ((PduR_DestType)6U)
#define PDUR_DEST_IPDUM         ((PduR_DestType)7U)
#define PDUR_DEST_SOAD          ((PduR_DestType)8U)
#define PDUR_DEST_SECOC         ((PduR_DestType)9U)

/** @brief 路由源所有者（用于 TX 确认按源分发）。 */
typedef uint8 PduR_OwnerType;
#define PDUR_OWNER_COM          ((PduR_OwnerType)0U)
#define PDUR_OWNER_DCM          ((PduR_OwnerType)1U)
#define PDUR_OWNER_CANNM        ((PduR_OwnerType)2U)
#define PDUR_OWNER_UDPNM        ((PduR_OwnerType)3U)
#define PDUR_OWNER_J1939DCM     ((PduR_OwnerType)4U)
#define PDUR_OWNER_NONE         ((PduR_OwnerType)0xFFU)

/** @brief 单源最多路由目标数。 */
#define PDUR_MAX_DEST_PER_SRC   ((uint8)4U)

/** @brief 路由表项（对外配置视图）。 */
typedef struct PduR_RouteType_tag {
    PduIdType     srcPdu;
    PduIdType     destPdu;
    PduR_DestType dest;
} PduR_RouteType;

/** @brief 单条路由目标。 */
typedef struct PduR_RouteEntryType_tag {
    PduR_DestType target;       /**< 目标模块。 */
    PduIdType     destHandleId; /**< 目标侧 PDU 句柄。 */
    boolean       enableGw;     /**< 是否启用网关转发。 */
} PduR_RouteEntryType;

/** @brief 源 PDU 路由配置（一源多目标）。 */
typedef struct PduR_SourceRouteType_tag {
    uint8                destCount;
    PduR_RouteEntryType  entry[PDUR_MAX_DEST_PER_SRC];
} PduR_SourceRouteType;

/** @brief PduR 运行统计。 */
typedef struct PduR_StatisticsType_tag {
    uint32 TxRequests;
    uint32 TxRouteCount;
    uint32 TxFailures;
    uint32 RxIndications;
    uint32 RxDelivered;
    uint32 GwForwarded;
    uint32 TpRxOk;
    uint32 TpRxDropped;
} PduR_StatisticsType;

/** @brief 初始化。 */
void PduR_Init(void);
/** @brief 反初始化。 */
void PduR_DeInit(void);
/** @brief 查询是否已初始化。 */
boolean PduR_IsInitialized(void);

/** @brief 通用发送（按路由表分发，一源可多目标）。 */
Std_ReturnType PduR_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

/* 各模块专用入口（AUTOSAR 风格）。 */
Std_ReturnType PduR_ComTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
Std_ReturnType PduR_DcmTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
Std_ReturnType PduR_SoAdTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
Std_ReturnType PduR_SecOCTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

/* 通用上行路由（按 RX 路由表分发到 Com/Dcm/SecOC/IpduM）。 */
void PduR_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/* 总线接口回调。 */
void PduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void PduR_CanIfTxConfirmation(PduIdType TxPduId, NotifResultType result);
void PduR_LinIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void PduR_LinIfTxConfirmation(PduIdType TxPduId, NotifResultType result);
void PduR_EthIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void PduR_EthIfTxConfirmation(PduIdType TxPduId);
void PduR_SoAdRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void PduR_SoAdTxConfirmation(PduIdType TxPduId);

/* CAN TP 接口。 */
BufReq_ReturnType PduR_CanTpStartOfReception(PduIdType id,
                                             const PduInfoType *info,
                                             PduLengthType TpSduLength,
                                             PduLengthType *bufferSizePtr);
BufReq_ReturnType PduR_CanTpCopyRxData(PduIdType id, const PduInfoType *info,
                                       PduLengthType *bufferSizePtr);
void PduR_CanTpRxIndication(PduIdType id, NotifResultType result);
BufReq_ReturnType PduR_CanTpCopyTxData(PduIdType id, const PduInfoType *info,
                                       const RetryInfoType *retry,
                                       PduLengthType *availableDataPtr);
void PduR_CanTpTxConfirmation(PduIdType id, NotifResultType result);

/* SoAd TP 接口（复用静态 TP 缓冲池）。 */
BufReq_ReturnType PduR_SoAdStartOfReception(PduIdType id,
                                            const PduInfoType *info,
                                            PduLengthType TpSduLength,
                                            PduLengthType *bufferSizePtr);
BufReq_ReturnType PduR_SoAdCopyRxData(PduIdType id, const PduInfoType *info,
                                      PduLengthType *bufferSizePtr);
void PduR_SoAdTpRxIndication(PduIdType id, NotifResultType result);
BufReq_ReturnType PduR_SoAdCopyTxData(PduIdType id, const PduInfoType *info,
                                      const RetryInfoType *retry,
                                      PduLengthType *availableDataPtr);
void PduR_SoAdTpTxConfirmation(PduIdType id, NotifResultType result);

/** @brief 使能/关闭某源 PDU 的路由。 */
Std_ReturnType PduR_EnableRouting(PduIdType srcPdu, boolean enable);

/** @brief 设置某源 PDU 的 TX 确认所有者（默认已按静态路由配置）。 */
Std_ReturnType PduR_SetSourceOwner(PduIdType srcPdu, PduR_OwnerType owner,
                                   PduIdType ownerPduId);
/** @brief 读取某源 PDU 的 TX 确认所有者。 */
Std_ReturnType PduR_GetSourceOwner(PduIdType srcPdu, PduR_OwnerType *owner,
                                   PduIdType *ownerPduId);

/** @brief 读取路由配置（源 PDU 索引）。 */
Std_ReturnType PduR_GetSourceRoute(PduIdType srcPdu,
                                   PduR_SourceRouteType *route);

/** @brief 读取累计统计。 */
Std_ReturnType PduR_GetStatistics(PduR_StatisticsType *stats);
/** @brief 清零统计。 */
void PduR_ResetStatistics(void);

/** @brief 读取版本信息。 */
void PduR_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* PDUR_H */
