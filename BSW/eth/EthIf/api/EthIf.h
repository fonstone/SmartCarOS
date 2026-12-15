/**
 * @file    EthIf.h
 * @brief   SmartCarOs 以太网接口层（Ethernet Interface）。
 *
 * 完成 PDU 与以太网帧的映射：802.1Q VLAN 插入/剥离/过滤、多优先级发送队列、
 * 按 EtherType 分流与统计。上层模块可注册接收处理函数，未注册时送 PduR。
 */

#ifndef ETHIF_H
#define ETHIF_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Eth.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 本层 PDU 数量。 */
#define ETHIF_NUM_PDU               ((PduIdType)8U)
/** @brief 以太网帧头长度（目的/源 MAC + 类型）。 */
#define ETHIF_HEADER_LENGTH         ((uint16)14U)
/** @brief VLAN 标签长度。 */
#define ETHIF_VLAN_TAG_LENGTH       ((uint16)4U)
/** @brief VLAN TPID（802.1Q）。 */
#define ETHIF_VLAN_TPID             ((uint16)0x8100U)
/** @brief 普通 PDU 可承载的最大载荷（预留 VLAN 标签）。 */
#define ETHIF_MAX_PAYLOAD \
    ((uint16)(ETH_MAX_FRAME_LEN - ETHIF_HEADER_LENGTH - ETHIF_VLAN_TAG_LENGTH))
/** @brief 开关端口（原始帧）PDU 起始号。 */
#define ETHIF_SWITCH_PDU_BASE       ((PduIdType)4U)
/** @brief 常用 PDU 编号。 */
#define ETHIF_PDU_PTP               ((PduIdType)0U)
#define ETHIF_PDU_IPV4              ((PduIdType)1U)
#define ETHIF_PDU_ARP               ((PduIdType)2U)
#define ETHIF_PDU_IPV6              ((PduIdType)3U)
/** @brief 发送优先级队列数量。 */
#define ETHIF_TX_PRIORITIES         ((uint8)8U)
/** @brief 每优先级队列深度。 */
#define ETHIF_TX_QUEUE_DEPTH        ((uint8)2U)
/** @brief 最大 VLAN ID。 */
#define ETHIF_MAX_VLAN_ID           ((uint16)0x0FFFU)

/** @brief 控制器配置（静态配置视图）。 */
typedef struct EthIf_CtrlConfigType_tag {
    uint8   ctrlIdx;
    uint8   txPriorityNum;
    uint16  txBufDepth;
    uint16  rxBufDepth;
    uint16  mtu;
    boolean vlanEnable;
    uint16  defaultVlanId;
    uint8   macAddr[6];
} EthIf_CtrlConfigType;

/** @brief 运行统计。 */
typedef struct EthIf_StatisticsType_tag {
    uint32 TxFrames;
    uint32 TxConfirmed;
    uint32 TxDropped;
    uint32 RxFrames;
    uint32 RxDropped;
    uint32 TxBytes;
} EthIf_StatisticsType;

/** @brief 接收处理函数原型。 */
typedef void (*EthIf_RxHandlerType)(PduIdType RxPduId,
                                    const PduInfoType *PduInfoPtr);

/** @brief 初始化以太网接口层（同时初始化 Eth 驱动）。 */
void EthIf_Init(void);
/** @brief 查询是否已初始化。 */
boolean EthIf_IsInitialized(void);
/** @brief 反初始化。 */
void EthIf_DeInit(void);

/** @brief 周期主函数：排空优先级发送队列并驱动 Eth 主函数。 */
void EthIf_MainFunction(void);

/** @brief 发送一个 PDU（使用默认目的 MAC/VLAN）。 */
Std_ReturnType EthIf_Transmit(PduIdType TxPduId,
                              const PduInfoType *PduInfoPtr);

/** @brief 发送一个 PDU（指定目的 MAC、VLAN ID 与 PCP）。 */
Std_ReturnType EthIf_TransmitEx(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr,
                                const uint8 *dstMac, uint16 vlanId, uint8 pcp);

/** @brief 接收指示（由 Eth 驱动调用，RxPduId 为控制器号）。 */
void EthIf_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/** @brief 发送确认（由 Eth 驱动调用）。 */
void EthIf_TxConfirmation(PduIdType TxPduId);

/** @brief 设置控制器模式。 */
Std_ReturnType EthIf_SetControllerMode(uint8 ControllerId, uint8 mode);
/** @brief 读取控制器模式。 */
Std_ReturnType EthIf_GetControllerMode(uint8 ControllerId, uint8 *mode);
/** @brief 读取控制器链路状态。 */
boolean EthIf_GetLinkState(uint8 ControllerId);
/** @brief 配置控制器 VLAN 使能与默认 VID。 */
Std_ReturnType EthIf_SetVlanConfig(uint8 ControllerId, boolean enable,
                                   uint16 defaultVlanId);
/** @brief 读取控制器 VLAN 配置。 */
Std_ReturnType EthIf_GetVlanConfig(uint8 ControllerId, boolean *enable,
                                   uint16 *defaultVlanId);

/** @brief 注册 PDU 接收处理函数（NULL_PTR 注销）。 */
Std_ReturnType EthIf_RegisterRxHandler(PduIdType RxPduId,
                                       EthIf_RxHandlerType handler);

/** @brief 读取控制器统计。 */
Std_ReturnType EthIf_GetStatistics(uint8 ControllerId,
                                   EthIf_StatisticsType *stats);

/** @brief 读取版本信息。 */
void EthIf_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* ETHIF_H */
