/**
 * @file    CanNm.h
 * @brief   SmartCarOs CAN 网络管理（CAN Network Management）。
 */

#ifndef CANNM_H
#define CANNM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 网络状态。 */
typedef uint8 CanNm_StateType;
#define CANNM_STATE_BUS_SLEEP           ((CanNm_StateType)0U)
#define CANNM_STATE_PREPARE_BUS_SLEEP   ((CanNm_StateType)1U)
#define CANNM_STATE_READY_SLEEP         ((CanNm_StateType)2U)
#define CANNM_STATE_NORMAL              ((CanNm_StateType)3U)

#define CANNM_NUM_CHANNELS  ((uint8)BSW_CFG_CANNM_MAX_CHANNEL)

/** @brief 初始化。 */
void CanNm_Init(void);
/** @brief 周期主函数。 */
void CanNm_MainFunction(void);

/** @brief 网络请求。 */
Std_ReturnType CanNm_NetworkRequest(uint8 channel);
/** @brief 网络释放。 */
Std_ReturnType CanNm_NetworkRelease(uint8 channel);
/** @brief 读取状态。 */
uint8 CanNm_GetState(uint8 channel);
/** @brief 读取 NM PDU 数据。 */
Std_ReturnType CanNm_GetPduData(uint8 channel, uint8 *data, uint8 *length);
/** @brief 写入用户数据。 */
Std_ReturnType CanNm_SetUserData(uint8 channel, const uint8 *data, uint8 length);
/** @brief 接收指示。 */
void CanNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 发送确认。 */
void CanNm_TxConfirmation(PduIdType TxPduId);
/** @brief 读取 PN 位向量。 */
uint32 CanNm_GetPncVector(uint8 channel);
/** @brief 设置 PN 过滤掩码。 */
Std_ReturnType CanNm_SetPncFilterMask(uint8 channel, uint32 mask);
/** @brief 读取版本信息。 */
void CanNm_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* CANNM_H */
