/**
 * @file    OsekNM.h
 * @brief   SmartCarOs OSEK/VDX 网络管理兼容层（直接 NM / 环 NM）。
 *
 * 直接模式周期发送 NM 报文；环模式按逻辑环令牌传递，只有令牌持有者发送
 * 报文，接收前驱节点报文后获得令牌，令牌丢失超时自动恢复并统计。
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
#define OSEKNM_TOKEN_TIMEOUT_CYCLES ((uint16)20U)
#define OSEKNM_REPEAT_CYCLES        ((uint16)10U)
#define OSEKNM_CYCLE_CYCLES         ((uint16)50U)
#define OSEKNM_TIMEOUT_CYCLES       ((uint16)200U)
#define OSEKNM_WAIT_SLEEP_CYCLES    ((uint16)150U)

/** @brief NM 状态。 */
typedef uint8 OsekNM_StateType;
#define OSEKNM_STATE_OFF                ((OsekNM_StateType)0U)
#define OSEKNM_STATE_BUS_SLEEP          ((OsekNM_StateType)1U)
#define OSEKNM_STATE_PREPARE_BUS_SLEEP  ((OsekNM_StateType)2U)
#define OSEKNM_STATE_READY_SLEEP        ((OsekNM_StateType)3U)
#define OSEKNM_STATE_NORMAL             ((OsekNM_StateType)4U)

/** @brief OSEK NM 模式。 */
typedef uint8 OsekNM_ModeType;
#define OSEKNM_MODE_DIRECT              ((OsekNM_ModeType)0U)
#define OSEKNM_MODE_RING                ((OsekNM_ModeType)1U)

/** @brief 统计。 */
typedef struct OsekNM_StatisticsType_tag {
    uint32 TxFrames;
    uint32 RxFrames;
    uint32 TokenLostRecovered;
    uint32 Wakeups;
    uint32 Sleeps;
} OsekNM_StatisticsType;

void OsekNM_Init(void);
void OsekNM_MainFunction(void);
Std_ReturnType OsekNM_NetworkRequest(uint8 channel);
Std_ReturnType OsekNM_NetworkRelease(uint8 channel);
Std_ReturnType OsekNM_PassiveStartUp(uint8 channel);
uint8 OsekNM_GetState(uint8 channel);
Std_ReturnType OsekNM_SetMode(uint8 channel, OsekNM_ModeType mode);
OsekNM_ModeType OsekNM_GetMode(uint8 channel);
Std_ReturnType OsekNM_SetRingConfig(uint8 channel, uint8 nodeId,
                                    uint8 predecessorId);
Std_ReturnType OsekNM_SetNodeId(uint8 channel, uint8 nodeId);
uint8 OsekNM_GetNodeId(uint8 channel);
void OsekNM_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
void OsekNM_TxConfirmation(PduIdType TxPduId);
Std_ReturnType OsekNM_GetPduData(uint8 channel, uint8 *data, uint8 *length);
Std_ReturnType OsekNM_GetStatistics(OsekNM_StatisticsType *stats);
/** @brief 设置通道映射（ComM 通道、PduR 与 CanIf 发送 PDU）。 */
Std_ReturnType OsekNM_SetChannelMapping(uint8 channel, uint8 comChannel,
                                        PduIdType pduRId, PduIdType canIfId);
/** @brief 读取通道映射。 */
Std_ReturnType OsekNM_GetChannelMapping(uint8 channel, uint8 *comChannel,
                                        PduIdType *pduRId, PduIdType *canIfId,
                                        boolean *valid);
void OsekNM_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief 目标板 HAL：发送 OSEK NM 帧（弱符号，默认成功）。 */
Std_ReturnType OsekNM_Hal_Transmit(uint8 channel, const uint8 *data,
                                   uint16 length);

#ifdef __cplusplus
}
#endif

#endif /* OSEKNM_H */
