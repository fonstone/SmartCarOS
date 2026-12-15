/**
 * @file    LinIf.h
 * @brief   SmartCarOs LIN 接口层（LIN Interface）。
 *
 * PDU 0..7 固定映射到 LIN 通道 0 的帧 ID 0x10..0x17；接收方向上送
 * PduR，发送确认维护每 PDU 的挂起标志。
 */

#ifndef LINIF_H
#define LINIF_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief LinIf 管理的 PDU 数量。 */
#define LINIF_NUM_PDUS          ((PduIdType)8U)
/** @brief LIN 通道数量。 */
#define LINIF_NUM_CHANNELS      ((uint8)BSW_CFG_LIN_MAX_CHANNEL)
/** @brief PDU 0..7 使用的物理 LIN 通道。 */
#define LINIF_PDU_CHANNEL       ((uint8)0U)
/** @brief PDU 0 对应的 LIN 帧 ID。 */
#define LINIF_FRAME_ID_BASE     ((uint8)0x10U)
/** @brief LIN 帧最大数据长度。 */
#define LINIF_MAX_DATA_LENGTH   ((uint8)8U)
/** @brief 调度表最大条目数。 */
#define LINIF_SCHEDULE_ENTRIES  ((uint8)8U)

/** @brief 控制器模式：休眠。 */
#define LINIF_CONTROLLER_MODE_SLEEP     ((uint8)0U)
/** @brief 控制器模式：唤醒中。 */
#define LINIF_CONTROLLER_MODE_WAKEUP    ((uint8)1U)
/** @brief 控制器模式：正常运行。 */
#define LINIF_CONTROLLER_MODE_STARTED   ((uint8)2U)

/**
 * @brief  初始化 LinIf。
 *
 * 所有通道默认进入 STARTED，PDU 发送挂起标志清零。
 */
void LinIf_Init(void);

/**
 * @brief  发送一个 LIN PDU。
 * @param  LinTxPduId  PDU 号，0..7。
 * @param  PduInfoPtr  PDU 数据，长度 1..8。
 * @return E_OK 表示已交给 Lin 驱动。
 */
Std_ReturnType LinIf_Transmit(PduIdType LinTxPduId,
                              const PduInfoType *PduInfoPtr);

/**
 * @brief  接收指示：把 LIN 帧上送 PduR。
 * @param  RxPduId     接收 PDU 号，0..7。
 * @param  PduInfoPtr  收到的数据。
 */
void LinIf_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  发送确认：清除对应 PDU 的挂起标志。
 * @param  LinTxPduId  已发送完成的 PDU 号。
 */
void LinIf_TxConfirmation(PduIdType LinTxPduId);

/**
 * @brief  设置 LIN 控制器模式。
 * @param  Channel  通道号，0..LINIF_NUM_CHANNELS-1。
 * @param  Mode     LINIF_CONTROLLER_MODE_*。
 * @return E_OK 表示模式已接受。
 */
Std_ReturnType LinIf_SetControllerMode(uint8 Channel, uint8 Mode);

/**
 * @brief  读取 LIN 控制器模式。
 * @param  Channel  通道号。
 * @return 当前模式；通道越界返回 LINIF_CONTROLLER_MODE_SLEEP。
 */
uint8 LinIf_GetControllerMode(uint8 Channel);

/**
 * @brief  配置 LIN 调度表。
 * @param  Channel   通道号。
 * @param  frameIds  帧 ID 数组。
 * @param  count     条目数（1..LINIF_SCHEDULE_ENTRIES）。
 * @param  periodMs  相邻帧间隔（ms）。
 */
Std_ReturnType LinIf_SetScheduleTable(uint8 Channel, const uint8 *frameIds,
                                      uint8 count, uint16 periodMs);

/**
 * @brief  启动/停止调度表。
 */
Std_ReturnType LinIf_SetScheduleTableActive(uint8 Channel, boolean active);

/**
 * @brief  周期主函数：推进主节点调度表发送。
 */
void LinIf_MainFunction(void);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void LinIf_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* LINIF_H */
