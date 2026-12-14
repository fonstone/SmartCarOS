/**
 * @file    SomeIp.h
 * @brief   SmartCarOs SOME/IP 报文编解码。
 *
 * 按 SOME/IP 16 字节头（Service ID / Method ID / Length / Client ID /
 * Session ID / Protocol Version / Interface Version / Message Type /
 * Return Code）以大端序组帧与解析，载荷经 SoAd 发送。
 */

#ifndef SOMEIP_H
#define SOMEIP_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief SOME/IP 头长度。 */
#define SOMEIP_HEADER_LENGTH        ((uint16)16U)
/** @brief 单帧最大长度（与套接字缓冲一致）。 */
#define SOMEIP_MAX_FRAME            ((uint16)256U)
/** @brief 单帧最大载荷。 */
#define SOMEIP_MAX_PAYLOAD          ((uint16)(SOMEIP_MAX_FRAME - SOMEIP_HEADER_LENGTH))
/** @brief 协议版本。 */
#define SOMEIP_PROTOCOL_VERSION     ((uint8)0x01U)
/** @brief 接口版本。 */
#define SOMEIP_INTERFACE_VERSION    ((uint8)0x01U)
/** @brief 本端 Client ID。 */
#define SOMEIP_CLIENT_ID            ((uint16)0x0000U)
/** @brief SOME/IP 使用的 SoAd PDU。 */
#define SOMEIP_PDU_ID               ((PduIdType)1U)
/** @brief 发送重试队列深度。 */
#define SOMEIP_QUEUE_DEPTH          ((uint8)4U)

/** @brief 报文类型。 */
typedef uint8 SomeIp_MessageTypeType;
#define SOMEIP_MSG_REQUEST              ((SomeIp_MessageTypeType)0x00U)
#define SOMEIP_MSG_REQUEST_NO_RETURN    ((SomeIp_MessageTypeType)0x01U)
#define SOMEIP_MSG_NOTIFICATION         ((SomeIp_MessageTypeType)0x02U)
#define SOMEIP_MSG_RESPONSE             ((SomeIp_MessageTypeType)0x80U)
#define SOMEIP_MSG_ERROR                ((SomeIp_MessageTypeType)0x81U)

/** @brief 返回码。 */
typedef uint8 SomeIp_ReturnCodeType;
#define SOMEIP_RET_OK                   ((SomeIp_ReturnCodeType)0x00U)
#define SOMEIP_RET_NOT_OK               ((SomeIp_ReturnCodeType)0x01U)
#define SOMEIP_RET_UNKNOWN_SERVICE      ((SomeIp_ReturnCodeType)0x02U)
#define SOMEIP_RET_UNKNOWN_METHOD       ((SomeIp_ReturnCodeType)0x03U)
#define SOMEIP_RET_NOT_READY            ((SomeIp_ReturnCodeType)0x04U)

/**
 * @brief  初始化 SOME/IP 模块。
 */
void SomeIp_Init(void);

/**
 * @brief  周期主函数：重试因套接字拥塞未能发出的帧。
 */
void SomeIp_MainFunction(void);

/**
 * @brief  发送 Request 报文。
 * @param  serviceId 服务 ID。
 * @param  methodId  方法 ID。
 * @param  payload   载荷（可为 NULL，此时 len 必须为 0）。
 * @param  len       载荷长度（0..SOMEIP_MAX_PAYLOAD）。
 * @return E_OK 表示已发送或已入重试队列。
 */
Std_ReturnType SomeIp_Send(uint16 serviceId, uint16 methodId,
                           const uint8 *payload, uint16 len);

/**
 * @brief  发送指定类型的 SOME/IP 报文（用于 Response/Notification）。
 * @param  serviceId   服务 ID。
 * @param  methodId    方法 ID。
 * @param  messageType 报文类型。
 * @param  payload     载荷。
 * @param  len         载荷长度。
 * @return E_OK 表示已发送或已入重试队列。
 */
Std_ReturnType SomeIp_SendMessage(uint16 serviceId, uint16 methodId,
                                  SomeIp_MessageTypeType messageType,
                                  const uint8 *payload, uint16 len);

/**
 * @brief  解析一帧 SOME/IP 报文。
 * @param  frame       输入帧。
 * @param  len         帧长。
 * @param  serviceId   输出服务 ID。
 * @param  methodId    输出方法 ID。
 * @param  payload     输出载荷缓冲。
 * @param  capacity    载荷缓冲容量。
 * @param  payloadLen  输出载荷长度。
 * @return E_OK 表示解析成功。
 */
Std_ReturnType SomeIp_Receive(const uint8 *frame, uint16 len,
                              uint16 *serviceId, uint16 *methodId,
                              uint8 *payload, uint16 capacity,
                              uint16 *payloadLen);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void SomeIp_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* SOMEIP_H */
