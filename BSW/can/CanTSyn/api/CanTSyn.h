/**
 * @file    CanTSyn.h
 * @brief   SmartCarOs CAN 时间同步（CAN Time Synchronization）。
 */

#ifndef CANTSYN_H
#define CANTSYN_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 同步角色。 */
typedef uint8 CanTSyn_RoleType;
#define CANTSYN_ROLE_MASTER ((CanTSyn_RoleType)0U)
#define CANTSYN_ROLE_SLAVE  ((CanTSyn_RoleType)1U)

/** @brief 初始化。 */
void CanTSyn_Init(void);
/** @brief 周期主函数。 */
void CanTSyn_MainFunction(void);

/** @brief 发送时间同步帧。 */
Std_ReturnType CanTSyn_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);
/** @brief 接收时间同步帧。 */
void CanTSyn_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 读取全局时间。 */
Std_ReturnType CanTSyn_GetTime(uint32 *seconds, uint32 *nanoseconds);
/** @brief 设置角色。 */
Std_ReturnType CanTSyn_SetRole(CanTSyn_RoleType role);
/** @brief 读取版本信息。 */
void CanTSyn_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：上次调用以来的纳秒数（目标板实现）。 */
uint32 CanTSyn_Hal_GetElapsedNanoseconds(void);

#ifdef __cplusplus
}
#endif

#endif /* CANTSYN_H */
