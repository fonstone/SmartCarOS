/**
 * @file    Com.h
 * @brief   SmartCarOs 信号层通信（COM）。
 *
 * 负责信号打包/解包、I-PDU 组帧、周期/事件发送、更新位维护与接收回调。
 */

#ifndef COM_H
#define COM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 信号 ID。 */
typedef uint16 Com_SignalIdType;
/** @brief I-PDU ID。 */
typedef uint16 Com_IPduIdType;

/** @brief 发送触发模式。 */
typedef uint8 Com_IPduModeType;
#define COM_IPDU_MODE_PERIODIC  ((Com_IPduModeType)0U)
#define COM_IPDU_MODE_EVENT     ((Com_IPduModeType)1U)
#define COM_IPDU_MODE_MIXED     ((Com_IPduModeType)2U)

/** @brief 信号数据类型。 */
typedef uint8 Com_SignalTypeType;
#define COM_SIGNAL_TYPE_BOOLEAN ((Com_SignalTypeType)0U)
#define COM_SIGNAL_TYPE_UINT8   ((Com_SignalTypeType)1U)
#define COM_SIGNAL_TYPE_SINT8   ((Com_SignalTypeType)2U)
#define COM_SIGNAL_TYPE_UINT16  ((Com_SignalTypeType)3U)
#define COM_SIGNAL_TYPE_SINT16  ((Com_SignalTypeType)4U)
#define COM_SIGNAL_TYPE_UINT32  ((Com_SignalTypeType)5U)
#define COM_SIGNAL_TYPE_SINT32  ((Com_SignalTypeType)6U)

/** @brief 模块状态。 */
typedef uint8 Com_StatusType;
#define COM_UNINIT  ((Com_StatusType)0U)
#define COM_INIT    ((Com_StatusType)1U)

/** @brief 接收回调原型。 */
typedef void (*Com_RxCallbackType)(Com_SignalIdType signalId);

/** @brief 信号配置。 */
typedef struct Com_SignalConfigType_tag {
    Com_IPduIdType     ipduId;
    uint16             startBit;
    uint8              bitSize;
    Com_SignalTypeType type;
    boolean            updateBit;
    boolean            isBigEndian;
} Com_SignalConfigType;

/** @brief I-PDU 配置。 */
typedef struct Com_IPduConfigType_tag {
    uint16          length;         /* 字节 */
    uint16          cycleMs;
    Com_IPduModeType mode;
    uint16          group;
} Com_IPduConfigType;

/** @brief 初始化。 */
void Com_Init(void);
/** @brief 反初始化。 */
void Com_DeInit(void);

/** @brief 发送信号（写入 I-PDU 影子缓冲）。 */
Std_ReturnType Com_SendSignal(Com_SignalIdType signalId, const void *signalData);
/** @brief 接收信号。 */
Std_ReturnType Com_ReceiveSignal(Com_SignalIdType signalId, void *signalData);
/** @brief 失效信号（清零并置更新位）。 */
Std_ReturnType Com_InvalidateSignal(Com_SignalIdType signalId);
/** @brief 更新影子信号（不触发发送）。 */
Std_ReturnType Com_UpdateShadowSignal(Com_SignalIdType signalId,
                                      const void *signalData);

/** @brief 触发 I-PDU 立即发送。 */
Std_ReturnType Com_TriggerIPDUSend(Com_IPduIdType ipduId);
/** @brief 带元数据触发发送。 */
Std_ReturnType Com_TriggerIPDUSendWithMetaData(Com_IPduIdType ipduId,
                                               const uint8 *metaData,
                                               uint8 metaDataLength);
/** @brief I-PDU 组控制。 */
Std_ReturnType Com_IPduGroupControl(uint16 groupId, boolean active);

/** @brief 周期发送主函数。 */
void Com_MainFunctionTx(void);
/** @brief 周期接收主函数。 */
void Com_MainFunctionRx(void);

/** @brief 接收指示（由 PduR 调用）。 */
void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 发送确认（由 PduR 调用）。 */
void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);

/** @brief 按位打包（支持大端/小端与任意非对齐位宽）。 */
void Com_PackSignal(uint8 *pduBuf, uint16 bitPos, uint8 bitLen, uint32 value,
                    boolean isBigEndian);
/** @brief 按位解包。 */
uint32 Com_UnpackSignal(const uint8 *pduBuf, uint16 bitPos, uint8 bitLen,
                        boolean isBigEndian);

/** @brief 读取/复位信号更新位状态。 */
boolean Com_GetSignalUpdateFlag(Com_SignalIdType signalId);
void Com_ResetSignalUpdateFlag(Com_SignalIdType signalId);

/** @brief 注册/注销信号接收回调。 */
Std_ReturnType Com_RegisterRxCallback(Com_SignalIdType signalId,
                                      Com_RxCallbackType callback);

/** @brief 读取模块状态。 */
Com_StatusType Com_GetStatus(void);
/** @brief 读取版本信息。 */
void Com_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* COM_H */
