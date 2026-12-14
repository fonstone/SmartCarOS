/**
 * @file    J1939Dcm.h
 * @brief   SmartCarOs J1939 诊断通信管理（J1939 Diagnostic Communication Manager）。
 *
 * 依据 Dem 中的 DTC 列表生成 DM1（当前激活 DTC）与 DM2（历史激活 DTC）
 * 报文，每帧 8 字节：2 字节灯状态 + 4 字节 DTC，其余字节填充 0xFF；
 * 周期广播 DM1，并处理 DM1/DM2 请求以及 DM3/DM11 清除请求。
 */

#ifndef J1939DCM_H
#define J1939DCM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* DM 报文 PGN。 */
#define J1939DCM_PGN_DM1                ((uint32)0x00FECAU)
#define J1939DCM_PGN_DM2                ((uint32)0x00FECBU)
#define J1939DCM_PGN_DM3                ((uint32)0x00FECCU)
#define J1939DCM_PGN_DM11               ((uint32)0x00FED3U)

/* 灯状态字节位（byte 0）。 */
#define J1939DCM_LAMP_MIL_ON            ((uint8)0x40U)
#define J1939DCM_LAMP_RSL_ON            ((uint8)0x10U)
#define J1939DCM_LAMP_AWL_ON            ((uint8)0x04U)
#define J1939DCM_LAMP_PL_ON             ((uint8)0x01U)

/**
 * @brief  初始化 J1939 诊断通信管理。
 */
void J1939Dcm_Init(void);

/**
 * @brief  周期主函数：每 1 秒广播一次 DM1。
 */
void J1939Dcm_MainFunction(void);

/**
 * @brief  接收 J1939 诊断请求（DM1/DM2 请求、DM3/DM11 清除）。
 * @param  RxPduId    接收 PDU 标识。
 * @param  PduInfoPtr 请求数据（至少 4 字节）。
 * @return E_OK 表示请求已处理。
 */
Std_ReturnType J1939Dcm_RxIndication(PduIdType RxPduId,
                                     const PduInfoType *PduInfoPtr);

/**
 * @brief  发送一帧 J1939 诊断报文（经 PduR 路由到 J1939 TP）。
 * @param  TxPduId    发送 PDU 标识。
 * @param  PduInfoPtr 待发送数据。
 * @return E_OK 表示已提交发送。
 */
Std_ReturnType J1939Dcm_Transmit(PduIdType TxPduId,
                                 const PduInfoType *PduInfoPtr);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出版本信息。
 */
void J1939Dcm_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* J1939DCM_H */
