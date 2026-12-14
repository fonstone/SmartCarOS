/**
 * @file    J1939Tp.h
 * @brief   SmartCarOs J1939 传输协议（J1939 Transport Protocol）。
 *
 * 支持 BAM（广播）与 CMDT（点对点，RTS/CTS/EOM_ACK）两种分段方式，
 * TP.CM 与 TP.DT 均通过 CanIf_Transmit 以 8 字节帧发出。
 *
 * PDU 映射：通道 n 的 TP.CM 使用 CanIf TX PDU n，TP.DT 使用 PDU 4+n。
 * 目的地址由 PduInfoType.SduMetaDataPtr[0] 给出（0xFF 表示广播），
 * 未提供元数据时按 BAM 广播处理。
 */

#ifndef J1939TP_H
#define J1939TP_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief J1939 TP 通道数量。 */
#define J1939TP_NUM_CHANNELS        ((uint8)2U)
/** @brief 单个 SDU 的最大长度（255 包 × 7 字节）。 */
#define J1939TP_MAX_SDU             ((uint16)1785U)
/** @brief TP.DT 每帧有效数据字节数。 */
#define J1939TP_DT_PAYLOAD          ((uint8)7U)
/** @brief TP.CM 帧长度。 */
#define J1939TP_CM_LENGTH           ((uint8)8U)
/** @brief TP.CM 使用的 CanIf TX PDU 基址。 */
#define J1939TP_CM_PDU_BASE         ((PduIdType)0U)
/** @brief TP.DT 使用的 CanIf TX PDU 基址。 */
#define J1939TP_DT_PDU_BASE         ((PduIdType)4U)
/** @brief 本工程使用的默认 PGN。 */
#define J1939TP_DEFAULT_PGN         ((uint32)0x00FF00U)
/** @brief 广播地址。 */
#define J1939TP_BROADCAST_ADDRESS   ((uint8)0xFFU)
/** @brief 等待 CTS 的超时周期数（100 × 10ms）。 */
#define J1939TP_CTS_TIMEOUT         ((uint16)100U)
/** @brief 等待 EOM_ACK 的超时周期数（100 × 10ms）。 */
#define J1939TP_EOM_TIMEOUT         ((uint16)100U)
/** @brief BAM 相邻 TP.DT 的间隔周期数（50ms）。 */
#define J1939TP_BAM_GAP_CYCLES      ((uint16)5U)

/** @brief TP.CM：连接请求（RTS）。 */
#define J1939TP_CM_RTS              ((uint8)0x10U)
/** @brief TP.CM：允许发送（CTS）。 */
#define J1939TP_CM_CTS              ((uint8)0x11U)
/** @brief TP.CM：传输结束确认（EOM_ACK）。 */
#define J1939TP_CM_EOM_ACK          ((uint8)0x13U)
/** @brief TP.CM：广播宣告（BAM）。 */
#define J1939TP_CM_BAM              ((uint8)0x20U)
/** @brief TP.CM：连接中止（ABORT）。 */
#define J1939TP_CM_ABORT            ((uint8)0xFFU)

/**
 * @brief  初始化 J1939 TP。
 */
void J1939Tp_Init(void);

/**
 * @brief  周期主函数：发送 TP.DT、处理 CTS/EOM 超时。
 */
void J1939Tp_MainFunction(void);

/**
 * @brief  发送一个 SDU（自动选择 BAM 或 CMDT）。
 * @param  TxPduId    上层 PDU 号，通道 = TxPduId % J1939TP_NUM_CHANNELS。
 * @param  PduInfoPtr SDU 数据，长度 1..J1939TP_MAX_SDU。
 * @return E_OK 表示首帧（TP.CM）已发出。
 */
Std_ReturnType J1939Tp_Transmit(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr);

/**
 * @brief  接收指示：解析 TP.CM 与 TP.DT。
 * @param  RxPduId    接收 PDU 号。
 * @param  PduInfoPtr 收到的 8 字节帧。
 */
void J1939Tp_RxIndication(PduIdType RxPduId,
                          const PduInfoType *PduInfoPtr);

/**
 * @brief  发送确认。
 * @param  TxPduId 已完成发送的 PDU 号。
 * @param  result  E_OK 表示成功，其余值终止当前传输。
 */
void J1939Tp_TxConfirmation(PduIdType TxPduId, Std_ReturnType result);

/**
 * @brief  读取已重组完成的接收 SDU（读取后清空）。
 * @param  channel 通道号，0..J1939TP_NUM_CHANNELS-1。
 * @param  data    输出缓冲，至少 J1939TP_MAX_SDU 字节。
 * @param  length  输出实际长度，不可为 NULL_PTR。
 * @return E_OK 表示有完整 SDU 可取。
 */
Std_ReturnType J1939Tp_GetRxData(uint8 channel, uint8 *data, uint16 *length);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void J1939Tp_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* J1939TP_H */
