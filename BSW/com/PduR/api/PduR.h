/**
 * @file    PduR.h
 * @brief   SmartCarOs PDU 路由器（PDU Router）。
 *
 * 作为通信栈枢纽：按路由表把上行/下行 PDU 分发到 Com、CanIf、CanTp、
 * Dcm、SoAd 等模块；大 PDU（TP）使用静态缓冲池，避免动态分配。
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

/** @brief 路由表项。 */
typedef struct PduR_RouteType_tag {
    PduIdType     srcPdu;
    PduIdType     destPdu;
    PduR_DestType dest;
} PduR_RouteType;

/** @brief 初始化。 */
void PduR_Init(void);
/** @brief 反初始化。 */
void PduR_DeInit(void);

/** @brief 通用发送（按路由表分发）。 */
Std_ReturnType PduR_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

/* 各模块专用入口（AUTOSAR 风格）。 */
Std_ReturnType PduR_ComTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
Std_ReturnType PduR_DcmTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
Std_ReturnType PduR_SoAdTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
Std_ReturnType PduR_SecOCTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

/* TP 接口。 */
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

/* 总线接口回调。 */
void PduR_CanIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void PduR_CanIfTxConfirmation(PduIdType TxPduId, NotifResultType result);
void PduR_LinIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void PduR_EthIfRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/** @brief 使能/关闭某路由。 */
Std_ReturnType PduR_EnableRouting(PduIdType srcPdu, boolean enable);

/** @brief 读取版本信息。 */
void PduR_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* PDUR_H */
