/**
 * @file    EthIf.h
 * @brief   SmartCarOs 以太网接口层（Ethernet Interface）。
 *
 * 完成 PDU 与以太网帧的映射：发送时按 PDU 配置的以太网类型组帧，
 * 接收时按以太网类型分流。上层模块（EthTSyn、EthFw）可注册
 * 接收处理函数，未注册的 PDU 默认送 PduR。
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
/** @brief 普通 PDU 可承载的最大载荷。 */
#define ETHIF_MAX_PAYLOAD           ((uint16)(ETH_FRAME_SIZE - ETHIF_HEADER_LENGTH))
/** @brief 开关端口（原始帧）PDU 起始号。 */
#define ETHIF_SWITCH_PDU_BASE       ((PduIdType)4U)

/**
 * @brief  接收处理函数原型。
 * @param  RxPduId      PDU 号。
 * @param  PduInfoPtr   数据：原始帧 PDU 为完整以太网帧，其余为载荷。
 */
typedef void (*EthIf_RxHandlerType)(PduIdType RxPduId,
                                    const PduInfoType *PduInfoPtr);

/**
 * @brief  初始化以太网接口层（同时初始化 Eth 驱动）。
 */
void EthIf_Init(void);

/**
 * @brief  发送一个 PDU。
 * @param  TxPduId     PDU 号（0..ETHIF_NUM_PDU-1）。
 * @param  PduInfoPtr  待发送数据。
 * @return E_OK 表示已交给驱动。
 */
Std_ReturnType EthIf_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  接收指示（由 Eth 驱动调用）。
 * @param  RxPduId     控制器号。
 * @param  PduInfoPtr  完整以太网帧。
 */
void EthIf_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  发送确认（由 Eth 驱动调用，主机实现同步确认）。
 * @param  TxPduId 已发送的 PDU 号。
 */
void EthIf_TxConfirmation(PduIdType TxPduId);

/**
 * @brief  设置控制器模式。
 * @param  ControllerId 控制器号。
 * @param  mode         ETH_MODE_DOWN 或 ETH_MODE_ACTIVE。
 * @return E_OK 表示模式已生效。
 */
Std_ReturnType EthIf_SetControllerMode(uint8 ControllerId, uint8 mode);

/**
 * @brief  注册 PDU 接收处理函数（置 NULL_PTR 表示注销）。
 * @param  RxPduId  PDU 号。
 * @param  handler  处理函数。
 * @return E_OK 表示注册成功。
 */
Std_ReturnType EthIf_RegisterRxHandler(PduIdType RxPduId,
                                       EthIf_RxHandlerType handler);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void EthIf_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* ETHIF_H */
