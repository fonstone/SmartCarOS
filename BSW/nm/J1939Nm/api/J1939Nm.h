/**
 * @file    J1939Nm.h
 * @brief   SmartCarOs J1939 网络管理（J1939 Network Management）。
 *
 * 实现 J1939 地址声明（Address Claimed / Cannot Claim）与 NM 报文
 * 处理：网络请求/释放驱动 BUS_SLEEP/PREPARE_BUS_SLEEP/READY_SLEEP/
 * NORMAL 状态机，模式变化经 ComM_Nm_* 上报。
 */

#ifndef J1939NM_H
#define J1939NM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief J1939 NM 通道数量（CAN 通道 0/1）。 */
#define J1939NM_NUM_CHANNELS        ((uint8)2U)
/** @brief 地址声明报文使用的 CanIf TX PDU 基址。 */
#define J1939NM_AC_PDU_BASE         ((PduIdType)0U)
/** @brief NM 报文使用的 CanIf TX PDU 基址。 */
#define J1939NM_NM_PDU_BASE         ((PduIdType)4U)
/** @brief 默认首选地址基址。 */
#define J1939NM_DEFAULT_ADDRESS     ((uint8)0x80U)
/** @brief 可用的最大地址。 */
#define J1939NM_MAX_ADDRESS         ((uint8)0xFDU)
/** @brief 广播/无效地址。 */
#define J1939NM_NULL_ADDRESS        ((uint8)0xFFU)

/** @brief 报文类型：NM 报文。 */
#define J1939NM_MSG_NM              ((uint8)0x01U)
/** @brief 报文类型：地址声明。 */
#define J1939NM_MSG_ADDRESS_CLAIM   ((uint8)0x02U)
/** @brief 报文类型：无法声明地址。 */
#define J1939NM_MSG_CANNOT_CLAIM    ((uint8)0x03U)

/** @brief NM 状态。 */
typedef uint8 J1939Nm_StateType;
#define J1939NM_STATE_BUS_SLEEP           ((J1939Nm_StateType)0U)
#define J1939NM_STATE_PREPARE_BUS_SLEEP   ((J1939Nm_StateType)1U)
#define J1939NM_STATE_READY_SLEEP         ((J1939Nm_StateType)2U)
#define J1939NM_STATE_NORMAL              ((J1939Nm_StateType)3U)

/** @brief 地址声明状态。 */
typedef uint8 J1939Nm_AddressClaimStateType;
#define J1939NM_AC_NOT_CLAIMED      ((J1939Nm_AddressClaimStateType)0U)
#define J1939NM_AC_CLAIMING         ((J1939Nm_AddressClaimStateType)1U)
#define J1939NM_AC_CLAIMED          ((J1939Nm_AddressClaimStateType)2U)
#define J1939NM_AC_CANNOT_CLAIM     ((J1939Nm_AddressClaimStateType)3U)

/**
 * @brief  初始化 J1939 NM。
 */
void J1939Nm_Init(void);

/**
 * @brief  周期主函数：地址声明状态机 + NM 状态机 + 周期 NM 报文。
 */
void J1939Nm_MainFunction(void);

/**
 * @brief  请求网络。
 * @param  channel 通道号，0..J1939NM_NUM_CHANNELS-1。
 * @return E_OK 表示请求已记录。
 */
Std_ReturnType J1939Nm_NetworkRequest(uint8 channel);

/**
 * @brief  释放网络。
 * @param  channel 通道号，0..J1939NM_NUM_CHANNELS-1。
 * @return E_OK 表示释放已记录。
 */
Std_ReturnType J1939Nm_NetworkRelease(uint8 channel);

/**
 * @brief  读取 NM 状态。
 * @param  channel 通道号。
 * @return 当前状态；通道越界返回 J1939NM_STATE_BUS_SLEEP。
 */
uint8 J1939Nm_GetState(uint8 channel);

/**
 * @brief  接收指示：处理 NM/地址声明报文。
 * @param  RxPduId    接收 PDU 号。
 * @param  PduInfoPtr 收到的 8 字节报文。
 */
void J1939Nm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  发送确认。
 * @param  TxPduId 已完成发送的 PDU 号。
 */
void J1939Nm_TxConfirmation(PduIdType TxPduId);

/**
 * @brief  读取地址声明状态。
 * @param  channel 通道号。
 * @return 地址声明状态；通道越界返回 J1939NM_AC_NOT_CLAIMED。
 */
uint8 J1939Nm_GetAddressClaimState(uint8 channel);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void J1939Nm_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* J1939NM_H */
