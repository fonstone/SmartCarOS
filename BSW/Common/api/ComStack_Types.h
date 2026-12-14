/**
 * @file    ComStack_Types.h
 * @brief   SmartCarOs 通信栈公共类型（PDU / TP / 路由）。
 */

#ifndef COMSTACK_TYPES_H
#define COMSTACK_TYPES_H

#include "Std_Types.h"

/** @brief PDU 标识。 */
typedef uint16 PduIdType;
/** @brief PDU 长度（字节）。 */
typedef uint16 PduLengthType;

/** @brief 无效 PDU 标识。 */
#define PDUR_PDU_INVALID        ((PduIdType)0xFFFFU)
/** @brief 无效 PDU 长度。 */
#define PDUR_LENGTH_INVALID     ((PduLengthType)0xFFFFU)

/**
 * @brief PDU 信息。
 *
 * SduDataPtr 指向数据区；SduMetaDataPtr 用于安全/端到端附加区，可为空。
 */
typedef struct PduInfoType_tag {
    uint8        *SduDataPtr;
    uint8        *SduMetaDataPtr;
    PduLengthType SduLength;
} PduInfoType;

/** @brief 缓冲区请求返回值。 */
typedef enum BufReq_ReturnType_tag {
    BUFREQ_OK = 0,          /**< 成功 */
    BUFREQ_E_NOT_OK = 1,    /**< 失败 */
    BUFREQ_E_BUSY = 2,      /**< 忙，稍后重试 */
    BUFREQ_E_OVFL = 3       /**< 缓冲区溢出 */
} BufReq_ReturnType;

/** @brief TP 数据传输状态。 */
typedef enum TpDataStateType_tag {
    TP_DATACONF = 0,        /**< 已确认 */
    TP_DATARETRY = 1,       /**< 重试 */
    TP_CONFPENDING = 2      /**< 确认挂起 */
} TpDataStateType;

/** @brief TP 重试信息。 */
typedef struct RetryInfoType_tag {
    TpDataStateType TpDataState;
    PduLengthType   TxTpDataCnt;
} RetryInfoType;

/** @brief 通知结果。 */
typedef uint8 NotifResultType;
#define NTFRSLT_OK          ((NotifResultType)0x00U)
#define NTFRSLT_E_NOT_OK    ((NotifResultType)0x01U)
#define NTFRSLT_E_TIMEOUT_A ((NotifResultType)0x02U)
#define NTFRSLT_E_TIMEOUT_Bs ((NotifResultType)0x03U)
#define NTFRSLT_E_TIMEOUT_Cr ((NotifResultType)0x04U)
#define NTFRSLT_E_WRONG_SN  ((NotifResultType)0x05U)
#define NTFRSLT_E_NO_BUFFER ((NotifResultType)0x06U)
#define NTFRSLT_E_ABORT     ((NotifResultType)0x07U)

/** @brief 触发发送返回。 */
typedef enum TxConfirmationState_tag {
    TX_OFF = 0,
    TX_ON = 1
} TxConfirmationState;

/** @brief TP 参数类型。 */
typedef enum TPParameterType_tag {
    TP_STMIN = 0,
    TP_BS = 1,
    TP_BC = 2
} TPParameterType;

#endif /* COMSTACK_TYPES_H */
