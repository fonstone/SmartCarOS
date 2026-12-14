/**
 * @file    EthFw.h
 * @brief   SmartCarOs 以太网转发（Ethernet Forwarding / Switch）。
 *
 * 管理 4 个交换端口（对应 EthIf PDU 4..7），维护静态端口表与
 * 动态 MAC 转发表（FDB）：单播按表转发，广播/未知单播向其它端口泛洪。
 */

#ifndef ETHFW_H
#define ETHFW_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 交换端口数量。 */
#define ETHFW_NUM_PORTS             ((uint8)4U)
/** @brief MAC 转发表深度。 */
#define ETHFW_FDB_SIZE              ((uint8)8U)
/** @brief MAC 地址长度。 */
#define ETHFW_MAC_LENGTH            ((uint8)6U)
/** @brief 端口对应的 EthIf PDU 起始号。 */
#define ETHFW_ETHIF_PDU_BASE        ((PduIdType)4U)
/** @brief 最小以太网帧长（含帧头）。 */
#define ETHFW_MIN_FRAME_LENGTH      ((uint16)14U)

/** @brief 端口统计。 */
typedef struct EthFw_PortStatisticsType_tag {
    uint32 RxFrames;        /**< 端口接收帧数。 */
    uint32 TxFrames;        /**< 端口成功发送帧数。 */
    uint32 RxDropped;       /**< 因非法/同端口被丢弃的帧数。 */
    uint32 Forwarded;       /**< 实际转发帧数。 */
} EthFw_PortStatisticsType;

/**
 * @brief  初始化转发模块并注册 EthIf 端口接收处理函数。
 */
void EthFw_Init(void);

/**
 * @brief  从上层向指定端口发送一帧。
 * @param  TxPduId    端口对应的 EthIf PDU（4..7），或直接端口号（0..3）。
 * @param  PduInfoPtr 完整以太网帧。
 * @return E_OK 表示已交给 EthIf。
 */
Std_ReturnType EthFw_Transmit(PduIdType TxPduId,
                              const PduInfoType *PduInfoPtr);

/**
 * @brief  端口接收指示：学习源 MAC 并做出转发决策。
 * @param  RxPduId    端口对应的 EthIf PDU（4..7），或直接端口号（0..3）。
 * @param  PduInfoPtr 完整以太网帧。
 */
void EthFw_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  使能/关闭端口。
 * @param  port    端口号（0..ETHFW_NUM_PORTS-1）。
 * @param  enabled TRUE 表示使能。
 * @return E_OK 表示设置成功。
 */
Std_ReturnType EthFw_SetPortState(uint8 port, boolean enabled);

/**
 * @brief  读取端口统计。
 * @param  port  端口号。
 * @param  stats 输出统计。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType EthFw_GetPortStatistics(uint8 port,
                                       EthFw_PortStatisticsType *stats);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void EthFw_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* ETHFW_H */
