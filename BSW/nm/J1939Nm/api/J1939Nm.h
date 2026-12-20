/**
 * @file    J1939Nm.h
 * @brief   SmartCarOs J1939 网络管理（J1939 Network Management）。
 *
 * 支持地址声明（Address Claim）、NAME 优先级仲裁、Cannot Claim/换址重试、
 * 请求地址（0xEA00）与命令休眠（0xED00）处理、节点在线监控及 NM 状态机。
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
/** @brief 标准 J1939 PGN。 */
#define J1939NM_PGN_ADDRESS_CLAIMED ((uint32)0x00EE00UL)
#define J1939NM_PGN_REQUEST_ADDRESS ((uint32)0x00EA00UL)
#define J1939NM_PGN_COMMAND_SLEEP   ((uint32)0x00ED00UL)
#define J1939NM_PGN_NM              ((uint32)0x00EF00UL)

/** @brief 线格式：0=项目紧凑 8 字节帧（默认兼容），1=标准 29-bit CAN ID/64-bit NAME。 */
#define J1939NM_WIRE_COMPACT        ((uint8)0U)
#define J1939NM_WIRE_STANDARD       ((uint8)1U)

/** @brief 报文类型：NM 报文/地址声明/无法声明/请求地址/命令休眠。 */
#define J1939NM_MSG_NM              ((uint8)0x01U)
#define J1939NM_MSG_ADDRESS_CLAIM   ((uint8)0x02U)
#define J1939NM_MSG_CANNOT_CLAIM    ((uint8)0x03U)
#define J1939NM_MSG_REQUEST_ADDRESS ((uint8)0x04U)
#define J1939NM_MSG_COMMAND_SLEEP   ((uint8)0x05U)

/** @brief NM 状态（保留既有数值，增加 READY_BUS_SLEEP=4）。 */
typedef uint8 J1939Nm_StateType;
#define J1939NM_STATE_BUS_SLEEP           ((J1939Nm_StateType)0U)
#define J1939NM_STATE_PREPARE_BUS_SLEEP   ((J1939Nm_StateType)1U)
#define J1939NM_STATE_READY_SLEEP         ((J1939Nm_StateType)2U)
#define J1939NM_STATE_NORMAL              ((J1939Nm_StateType)3U)
#define J1939NM_STATE_READY_BUS_SLEEP     ((J1939Nm_StateType)4U)

/** @brief 地址声明状态。 */
typedef uint8 J1939Nm_AddressClaimStateType;
#define J1939NM_AC_NOT_CLAIMED      ((J1939Nm_AddressClaimStateType)0U)
#define J1939NM_AC_CLAIMING         ((J1939Nm_AddressClaimStateType)1U)
#define J1939NM_AC_CLAIMED          ((J1939Nm_AddressClaimStateType)2U)
#define J1939NM_AC_CANNOT_CLAIM     ((J1939Nm_AddressClaimStateType)3U)

/** @brief 统计。 */
typedef struct J1939Nm_StatisticsType_tag {
    uint32 TxFrames;
    uint32 RxFrames;
    uint32 AddressClaims;
    uint32 Conflicts;
    uint32 Wakeups;
    uint32 Sleeps;
    uint32 NodeTimeouts;
} J1939Nm_StatisticsType;

void J1939Nm_Init(void);
void J1939Nm_MainFunction(void);
Std_ReturnType J1939Nm_NetworkRequest(uint8 channel);
Std_ReturnType J1939Nm_NetworkRelease(uint8 channel);
Std_ReturnType J1939Nm_PassiveStartUp(uint8 channel);
uint8 J1939Nm_GetState(uint8 channel);
Std_ReturnType J1939Nm_SetName(uint8 channel, uint64 name);
uint64 J1939Nm_GetName(uint8 channel);
Std_ReturnType J1939Nm_SetPreferredAddress(uint8 channel, uint8 address);
uint8 J1939Nm_GetAddress(uint8 channel);
Std_ReturnType J1939Nm_StartAddressClaim(uint8 channel);
void J1939Nm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void J1939Nm_TxConfirmation(PduIdType TxPduId);
uint8 J1939Nm_GetAddressClaimState(uint8 channel);
boolean J1939Nm_IsNodeOnline(uint8 channel, uint8 address);
Std_ReturnType J1939Nm_GetStatistics(J1939Nm_StatisticsType *stats);
void J1939Nm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief 设置/读取线格式模式（标准模式保留紧凑模式默认兼容）。 */
Std_ReturnType J1939Nm_SetWireMode(uint8 Mode);
Std_ReturnType J1939Nm_GetWireMode(uint8 *Mode);
/** @brief 标准 J1939 29-bit CAN ID 组帧与解析辅助。 */
Std_ReturnType J1939Nm_BuildCanId(uint8 Priority, uint32 Pgn, uint8 SrcAddr,
                                  uint8 DstAddr, uint32 *CanId);
Std_ReturnType J1939Nm_ParseCanId(uint32 CanId, uint32 *Pgn, uint8 *Priority,
                                  uint8 *SrcAddr, uint8 *DstAddr);
/** @brief 标准线格式接收入口（由 CanIf/目标 HAL 提供 CanId 与数据）。 */
void J1939Nm_RxStandardFrame(uint8 Channel, uint32 CanId, const uint8 *Data,
                             uint8 Length);

/** @brief 目标板 HAL：发送 J1939 NM 帧（弱符号，默认成功）。 */
Std_ReturnType J1939Nm_Hal_Transmit(uint8 channel, const uint8 *data,
                                    uint16 length);
/** @brief 目标板 HAL：发送标准 29-bit CAN ID 帧（弱符号，默认成功）。 */
Std_ReturnType J1939Nm_Hal_TransmitFrame(uint8 channel, uint32 canId,
                                         const uint8 *data, uint8 length);

#ifdef __cplusplus
}
#endif

#endif /* J1939NM_H */
