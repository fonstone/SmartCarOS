/**
 * @file    Dlt.h
 * @brief   SmartCarOs 诊断日志与追踪（Diagnostic Log and Trace）。
 *
 * 日志先写入 32 条静态环形缓冲，再由 MainFunction 逐条序列化并通过
 * 弱符号钩子 Dlt_Hal_Output 输出；缓冲满时丢弃最旧记录。
 */

#ifndef DLT_H
#define DLT_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 严重级别（数值越大越详细）。 */
#define DLT_SEVERITY_FATAL              ((uint8)0x01U)
#define DLT_SEVERITY_ERROR              ((uint8)0x02U)
#define DLT_SEVERITY_WARN               ((uint8)0x03U)
#define DLT_SEVERITY_INFO               ((uint8)0x04U)
#define DLT_SEVERITY_DEBUG              ((uint8)0x05U)
#define DLT_SEVERITY_VERBOSE            ((uint8)0x06U)

/* 记录类型。 */
#define DLT_TYPE_LOG                    ((uint8)0x00U)  /**< 数值日志。 */
#define DLT_TYPE_STRING                 ((uint8)0x01U)  /**< 文本日志。 */

/**
 * @brief  初始化日志模块并清空环形缓冲。
 */
void Dlt_Init(void);

/**
 * @brief  周期主函数：把环形缓冲中的日志送往 HAL 输出。
 */
void Dlt_MainFunction(void);

/**
 * @brief  记录一条数值日志（INFO 级别）。
 * @param  messageId 日志消息 ID。
 * @param  value     数值。
 * @return E_OK 表示已入队。
 */
Std_ReturnType Dlt_SendLog(uint16 messageId, uint32 value);

/**
 * @brief  记录一条指定级别的数值日志。
 * @param  messageId 日志消息 ID。
 * @param  severity  严重级别（DLT_SEVERITY_*）。
 * @param  value     数值。
 * @return E_OK 表示已入队。
 */
Std_ReturnType Dlt_SendLogLevel(uint16 messageId, uint8 severity, uint32 value);

/**
 * @brief  记录一条文本日志（INFO 级别，最长 31 字符）。
 * @param  messageId 日志消息 ID。
 * @param  text      以 '\0' 结尾的文本。
 * @return E_OK 表示已入队。
 */
Std_ReturnType Dlt_SendString(uint16 messageId, const char *text);

/**
 * @brief  读取累计入队的日志条数。
 * @return 日志条数。
 */
uint32 Dlt_GetMessageCount(void);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出版本信息。
 */
void Dlt_GetVersionInfo(Std_VersionInfoType *versioninfo);

/**
 * @brief  HAL 输出钩子（目标板实现，主机为空实现）。
 * @param  data 序列化后的日志帧。
 * @param  len  帧长度。
 */
void Dlt_Hal_Output(const uint8 *data, uint16 len);

#ifdef __cplusplus
}
#endif

#endif /* DLT_H */
