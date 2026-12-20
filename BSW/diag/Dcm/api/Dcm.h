/**
 * @file    Dcm.h
 * @brief   SmartCarOs 诊断通信管理（Diagnostic Communication Manager）。
 *
 * 实现 ISO 14229-1（UDS）诊断服务器：会话管理、安全访问、DTC 读取、
 * DID 读写、IO 控制、例程控制以及 Flash 下载（0x34/0x36/0x37）。
 * 请求来自 PduR（CanTp 重组完成），响应经 PduR 发送到诊断 TP 通道。
 */

#ifndef DCM_H
#define DCM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/*------------------------------------------------------------------------------
 * 诊断会话
 *----------------------------------------------------------------------------*/
#define DCM_DEFAULT_SESSION             ((uint8)0x01U)
#define DCM_PROGRAMMING_SESSION         ((uint8)0x02U)
#define DCM_EXTENDED_SESSION            ((uint8)0x03U)
#define DCM_SAFETY_SYSTEM_SESSION       ((uint8)0x04U)

/*------------------------------------------------------------------------------
 * 安全等级
 *----------------------------------------------------------------------------*/
#define DCM_SECURITY_LEVEL_NONE         ((uint8)0x00U)
#define DCM_SECURITY_LEVEL_1            ((uint8)0x01U)
#define DCM_SECURITY_LEVEL_2            ((uint8)0x02U)
#define DCM_SECURITY_LEVEL_3            ((uint8)0x03U)

/*------------------------------------------------------------------------------
 * 服务标识（SID）
 *----------------------------------------------------------------------------*/
#define DCM_SID_DIAGNOSTIC_SESSION_CONTROL  ((uint8)0x10U)
#define DCM_SID_ECU_RESET                   ((uint8)0x11U)
#define DCM_SID_READ_DTC_INFORMATION        ((uint8)0x19U)
#define DCM_SID_READ_DATA_BY_IDENTIFIER     ((uint8)0x22U)
#define DCM_SID_SECURITY_ACCESS             ((uint8)0x27U)
#define DCM_SID_WRITE_DATA_BY_IDENTIFIER    ((uint8)0x2EU)
#define DCM_SID_IO_CONTROL_BY_IDENTIFIER    ((uint8)0x2FU)
#define DCM_SID_ROUTINE_CONTROL             ((uint8)0x31U)
#define DCM_SID_REQUEST_DOWNLOAD            ((uint8)0x34U)
#define DCM_SID_TRANSFER_DATA               ((uint8)0x36U)
#define DCM_SID_REQUEST_TRANSFER_EXIT       ((uint8)0x37U)
#define DCM_SID_TESTER_PRESENT              ((uint8)0x3EU)
#define DCM_SID_NEGATIVE_RESPONSE           ((uint8)0x7FU)

/*------------------------------------------------------------------------------
 * 负响应码（NRC）
 *----------------------------------------------------------------------------*/
#define DCM_NRC_SERVICE_NOT_SUPPORTED           ((uint8)0x11U)
#define DCM_NRC_SUBFUNCTION_NOT_SUPPORTED       ((uint8)0x12U)
#define DCM_NRC_INCORRECT_MESSAGE_LENGTH        ((uint8)0x13U)
#define DCM_NRC_RESPONSE_TOO_LONG               ((uint8)0x14U)
#define DCM_NRC_CONDITIONS_NOT_CORRECT          ((uint8)0x22U)
#define DCM_NRC_REQUEST_SEQUENCE_ERROR          ((uint8)0x24U)
#define DCM_NRC_REQUEST_OUT_OF_RANGE            ((uint8)0x31U)
#define DCM_NRC_SECURITY_ACCESS_DENIED          ((uint8)0x33U)
#define DCM_NRC_INVALID_KEY                     ((uint8)0x35U)
#define DCM_NRC_EXCEEDED_NUMBER_OF_ATTEMPTS     ((uint8)0x36U)
#define DCM_NRC_REQUIRED_TIME_DELAY_NOT_EXPIRED ((uint8)0x37U)
#define DCM_NRC_RESPONSE_PENDING                ((uint8)0x78U)
#define DCM_NRC_SUBFUNCTION_NOT_SUPPORTED_IN_ACTIVE_SESSION ((uint8)0x7EU)
#define DCM_NRC_SERVICE_NOT_SUPPORTED_IN_ACTIVE_SESSION     ((uint8)0x7FU)

/*------------------------------------------------------------------------------
 * 定时参数（毫秒）
 *----------------------------------------------------------------------------*/
#define DCM_P2_TIMEOUT_MS               ((uint32)50U)
#define DCM_P2_STAR_TIMEOUT_MS          ((uint32)5000U)
#define DCM_S3_TIMEOUT_MS               ((uint32)5000U)

/*------------------------------------------------------------------------------
 * 支持的 DID / 例程
 *----------------------------------------------------------------------------*/
#define DCM_DID_ACTIVE_SESSION          ((uint16)0xF186U)
#define DCM_DID_VIN                     ((uint16)0xF190U)
#define DCM_DID_SPARE_PART_NUMBER       ((uint16)0xF187U)
#define DCM_DID_SW_VERSION              ((uint16)0xF195U)
#define DCM_DID_IO_CONTROL              ((uint16)0x0100U)

#define DCM_ROUTINE_ERASE_MEMORY        ((uint16)0xFF00U)
#define DCM_ROUTINE_CHECK_PRECONDITIONS ((uint16)0x0203U)

/**
 * @brief  初始化诊断通信管理。
 */
void Dcm_Init(void);

/**
 * @brief  反初始化诊断通信管理。
 */
void Dcm_DeInit(void);

/**
 * @brief  周期主函数：P2/P2* 超时、S3 会话超时与复位请求处理。
 */
void Dcm_MainFunction(void);

/**
 * @brief  诊断请求接收指示（由 PduR 在 TP 重组完成后调用）。
 * @param  RxPduId    接收 PDU 标识。
 * @param  PduInfoPtr 请求数据。
 */
void Dcm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  发送确认回调（传输层调用）。
 */
void Dcm_TxConfirmation(PduIdType TxPduId, Std_ReturnType Result);

/**
 * @brief  请求进入待处理响应状态，P2 超时后发送 0x78 并启动 P2*。
 * @param  sid 当前请求服务标识。
 * @return E_OK 表示已进入待处理状态。
 */
Std_ReturnType Dcm_RequestPending(uint8 sid);

/**
 * @brief  完成待处理请求并发送最终响应。
 */
void Dcm_CompletePending(const uint8 *response, uint16 length);

/**
 * @brief  查询是否处于待处理响应状态。
 */
boolean Dcm_IsResponsePending(void);

/**
 * @brief  读取最近一次响应数据（用于诊断测试与追踪）。
 */
Std_ReturnType Dcm_GetLastResponse(uint8 *buffer, uint16 *length);

/**
 * @brief  设置当前诊断会话。
 * @param  session DCM_DEFAULT_SESSION / DCM_PROGRAMMING_SESSION / DCM_EXTENDED_SESSION。
 * @return E_OK 表示会话有效并已切换。
 */
Std_ReturnType Dcm_SetActiveSession(uint8 session);

/**
 * @brief  读取当前诊断会话。
 * @return 当前会话值。
 */
uint8 Dcm_GetActiveSession(void);

/**
 * @brief  读取当前安全等级。
 * @param  level 输出安全等级（0/1/2）。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Dcm_GetSecurityLevel(uint8 *level);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出版本信息。
 */
void Dcm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/**
 * @brief  设置安全访问失败锁定参数。
 * @param  MaxAttempts 允许的连续错误密钥次数（1..10）。
 * @param  DelayMs     超限后延时窗口（毫秒，期间返回 NRC 0x37）。
 * @param  LockMs      延时结束后仍未解锁的锁定窗口（毫秒，期间返回 NRC 0x36）。
 * @return E_OK 表示参数有效并已生效。
 */
Std_ReturnType Dcm_SetSecurityAttemptLimits(uint8 MaxAttempts, uint32 DelayMs,
                                            uint32 LockMs);
/**
 * @brief  配置会话切换/S3 超时是否复位安全访问失败锁定状态。
 */
Std_ReturnType Dcm_SetSecurityResetOnSession(boolean Enable);
/**
 * @brief  查询指定安全等级的失败计数与剩余延时/锁定时间。
 */
Std_ReturnType Dcm_GetSecurityLockState(uint8 Level, uint8 *FailedAttempts,
                                        uint32 *DelayRemainingMs,
                                        uint32 *LockRemainingMs);

/**
 * @brief  查询最近一次响应是否仍在等待传输确认/P2 重试。
 */
boolean Dcm_IsTxPending(void);

/**
 * @brief  HAL 复位钩子（目标板实现，主机为空实现）。
 */
void Dcm_Hal_Reset(void);

#ifdef __cplusplus
}
#endif

#endif /* DCM_H */
