/**
 * @file    CanIf.h
 * @brief   SmartCarOs CAN 接口层（CAN Interface）。
 */

#ifndef CANIF_H
#define CANIF_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Can.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief PDU 模式。 */
typedef uint8 CanIf_PduModeType;
#define CANIF_OFFLINE   ((CanIf_PduModeType)0U)
#define CANIF_TX_OFFLINE ((CanIf_PduModeType)1U)
#define CANIF_TX_ONLINE ((CanIf_PduModeType)2U)
#define CANIF_ONLINE    ((CanIf_PduModeType)3U)

/** @brief 接收邮箱。 */
typedef struct Can_HwType_tag {
    Can_IdType       CanId;
    Can_HwHandleType Hoh;
    uint8            ControllerId;
} Can_HwType;

/** @brief 初始化。 */
void CanIf_Init(void);
/** @brief 反初始化。 */
void CanIf_DeInit(void);
/** @brief 查询是否已初始化。 */
boolean CanIf_IsInitialized(void);

/** @brief 发送 PDU。 */
Std_ReturnType CanIf_Transmit(PduIdType CanTxPduId, const PduInfoType *PduInfoPtr);
/** @brief 接收指示。 */
void CanIf_RxIndication(Can_HwHandleType Hoh, const PduInfoType *PduInfoPtr);
/** @brief 发送确认。 */
void CanIf_TxConfirmation(PduIdType CanTxPduId);
/** @brief 取消指定 PDU 的待发送请求。 */
Std_ReturnType CanIf_CancelTx(PduIdType CanTxPduId);

/** @brief 控制器模式。 */
Std_ReturnType CanIf_SetControllerMode(uint8 ControllerId,
                                       Can_ControllerModeType mode);
Can_ControllerModeType CanIf_GetControllerMode(uint8 ControllerId);
/** @brief PDU 模式。 */
Std_ReturnType CanIf_SetPduMode(uint8 ControllerId, CanIf_PduModeType mode);
CanIf_PduModeType CanIf_GetPduMode(uint8 ControllerId);
/** @brief 读取版本信息。 */
void CanIf_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* CANIF_H */
