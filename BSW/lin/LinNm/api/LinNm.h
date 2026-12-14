/**
 * @file    LinNm.h
 * @brief   SmartCarOs LIN 网络管理（LIN Network Management）。
 *
 * 实现 BUS_SLEEP/PREPARE_BUS_SLEEP/READY_SLEEP/NORMAL 状态机；NM 报文
 * 通过 LinIf PDU 7（帧 ID 0x17）周期发送，状态变化通过 ComM_Nm_* 上报。
 */

#ifndef LINNM_H
#define LINNM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief LIN NM 通道数量。 */
#define LINNM_NUM_CHANNELS      ((uint8)BSW_CFG_LIN_MAX_CHANNEL)
/** @brief LIN 总线对应的 ComM 通道号。 */
#define LINNM_COMM_CHANNEL      ((uint8)2U)
/** @brief NM 报文使用的 LinIf PDU 号。 */
#define LINNM_NM_PDU_ID         ((PduIdType)7U)
/** @brief NM 报文长度（字节）。 */
#define LINNM_NM_PDU_LENGTH     ((uint8)8U)

/** @brief 网络管理状态。 */
typedef uint8 LinNm_StateType;
#define LINNM_STATE_BUS_SLEEP           ((LinNm_StateType)0U)
#define LINNM_STATE_PREPARE_BUS_SLEEP   ((LinNm_StateType)1U)
#define LINNM_STATE_READY_SLEEP         ((LinNm_StateType)2U)
#define LINNM_STATE_NORMAL              ((LinNm_StateType)3U)

/**
 * @brief  初始化 LinNm。
 */
void LinNm_Init(void);

/**
 * @brief  周期主函数：推进 NM 状态机并周期发送 NM 报文。
 */
void LinNm_MainFunction(void);

/**
 * @brief  请求网络。
 * @param  channel 通道号，0..LINNM_NUM_CHANNELS-1。
 * @return E_OK 表示请求已记录。
 */
Std_ReturnType LinNm_NetworkRequest(uint8 channel);

/**
 * @brief  释放网络。
 * @param  channel 通道号，0..LINNM_NUM_CHANNELS-1。
 * @return E_OK 表示释放已记录。
 */
Std_ReturnType LinNm_NetworkRelease(uint8 channel);

/**
 * @brief  读取 NM 状态。
 * @param  channel 通道号。
 * @return 当前状态；通道越界返回 LINNM_STATE_BUS_SLEEP。
 */
uint8 LinNm_GetState(uint8 channel);

/**
 * @brief  接收指示：处理对端 NM 报文。
 * @param  RxPduId    接收 PDU 号。
 * @param  PduInfoPtr 收到的 NM 报文。
 */
void LinNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  发送确认：清除 NM 报文发送挂起标志。
 * @param  TxPduId 已发送的 PDU 号。
 */
void LinNm_TxConfirmation(PduIdType TxPduId);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void LinNm_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* LINNM_H */
