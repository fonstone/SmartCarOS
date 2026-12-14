/**
 * @file    OsekNM.h
 * @brief   SmartCarOs OSEK/VDX 直接网络管理（OSEK NM）。
 *
 * 通过周期 NM 报文（环报文）维持网络：收到对端 NM 报文或本地
 * NetworkRequest 时进入 NORMAL，释放后经 READY_SLEEP、
 * PREPARE_BUS_SLEEP 回到 BUS_SLEEP。
 */

#ifndef OSEKNM_H
#define OSEKNM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief OSEK NM 通道数量。 */
#define OSEKNM_NUM_CHANNELS     ((uint8)BSW_CFG_CANNM_MAX_CHANNEL)
/** @brief NM 报文使用的 CanIf TX PDU 基址。 */
#define OSEKNM_NM_PDU_BASE      ((PduIdType)1U)
/** @brief NM 报文长度（字节）。 */
#define OSEKNM_FRAME_LENGTH     ((uint8)8U)
/** @brief 节点标识基址（写入 NM 报文首字节）。 */
#define OSEKNM_NODE_ID_BASE     ((uint8)0x80U)

/** @brief NM 状态。 */
typedef uint8 OsekNM_StateType;
#define OSEKNM_STATE_OFF                ((OsekNM_StateType)0U)
#define OSEKNM_STATE_BUS_SLEEP          ((OsekNM_StateType)1U)
#define OSEKNM_STATE_PREPARE_BUS_SLEEP  ((OsekNM_StateType)2U)
#define OSEKNM_STATE_READY_SLEEP        ((OsekNM_StateType)3U)
#define OSEKNM_STATE_NORMAL             ((OsekNM_StateType)4U)

/**
 * @brief  初始化 OSEK NM。
 */
void OsekNM_Init(void);

/**
 * @brief  周期主函数：推进 NM 状态机并周期发送环报文。
 */
void OsekNM_MainFunction(void);

/**
 * @brief  请求网络。
 * @param  channel 通道号，0..OSEKNM_NUM_CHANNELS-1。
 * @return E_OK 表示请求已记录。
 */
Std_ReturnType OsekNM_NetworkRequest(uint8 channel);

/**
 * @brief  释放网络。
 * @param  channel 通道号，0..OSEKNM_NUM_CHANNELS-1。
 * @return E_OK 表示释放已记录。
 */
Std_ReturnType OsekNM_NetworkRelease(uint8 channel);

/**
 * @brief  读取 NM 状态。
 * @param  channel 通道号。
 * @return 当前状态；通道越界返回 OSEKNM_STATE_OFF。
 */
uint8 OsekNM_GetState(uint8 channel);

/**
 * @brief  接收指示：处理对端环报文。
 * @param  RxPduId    接收 PDU 号。
 * @param  PduInfoPtr 收到的 NM 报文。
 */
void OsekNM_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void OsekNM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* OSEKNM_H */
