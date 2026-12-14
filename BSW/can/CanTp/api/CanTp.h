/**
 * @file    CanTp.h
 * @brief   SmartCarOs CAN 传输层（ISO 15765-2 简化实现）。
 */

#ifndef CANTP_H
#define CANTP_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CANTP_MAX_SDU   ((uint16)128U)

/** @brief 初始化。 */
void CanTp_Init(void);
/** @brief 反初始化。 */
void CanTp_DeInit(void);
/** @brief 周期主函数：推进多帧发送与超时。 */
void CanTp_MainFunction(void);

/** @brief 发送 SDU（自动选择单帧/多帧）。 */
Std_ReturnType CanTp_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
/** @brief 接收指示（来自 PduR/CanIf）。 */
void CanTp_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 发送确认。 */
void CanTp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);
/** @brief 读取版本信息。 */
void CanTp_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* CANTP_H */
