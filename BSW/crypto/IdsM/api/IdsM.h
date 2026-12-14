/**
 * @file    IdsM.h
 * @brief   SmartCarOs 入侵检测管理器（Intrusion Detection System Manager）。
 *
 * 以 32 条事件的静态环形缓冲记录安全事件，按事件号聚合计数，并对
 * 严重事件调用弱符号钩子 IdsM_Hal_Alarm 通知目标板。
 */

#ifndef IDSM_H
#define IDSM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 事件环形缓冲深度。 */
#define IDSM_NUM_EVENTS         ((uint16)32U)
/** @brief 聚合表容量（不同事件号）。 */
#define IDSM_MAX_AGGREGATED     ((uint16)16U)
/** @brief 无效事件号。 */
#define IDSM_EVENT_INVALID      ((uint16)0xFFFFU)

/** @brief 严重级别：提示。 */
#define IDSM_SEVERITY_INFO      ((uint8)0U)
/** @brief 严重级别：警告。 */
#define IDSM_SEVERITY_WARNING   ((uint8)1U)
/** @brief 严重级别：重要。 */
#define IDSM_SEVERITY_MAJOR     ((uint8)2U)
/** @brief 严重级别：严重（立即触发告警钩子）。 */
#define IDSM_SEVERITY_CRITICAL  ((uint8)3U)

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define IDSM_API_INIT               ((uint8)0x00U)
#define IDSM_API_GET_VERSION_INFO   ((uint8)0x01U)
#define IDSM_API_MAIN_FUNCTION      ((uint8)0x02U)
#define IDSM_API_REPORT_EVENT       ((uint8)0x03U)
#define IDSM_API_GET_EVENT_COUNT    ((uint8)0x04U)
#define IDSM_API_GET_EVENT          ((uint8)0x05U)

/**
 * @brief  初始化入侵检测管理器，清空事件与聚合表。
 */
void IdsM_Init(void);

/**
 * @brief  周期主函数：推进时间戳并按周期衰减聚合计数。
 */
void IdsM_MainFunction(void);

/**
 * @brief  上报一条安全事件。
 * @param  eventId  事件号。
 * @param  severity IDSM_SEVERITY_*，超出范围视为参数错误。
 * @return E_OK 已记录；E_NOT_OK 参数错误或未初始化。
 */
Std_ReturnType IdsM_ReportEvent(uint16 eventId, uint8 severity);

/**
 * @brief  读取当前缓冲中的事件数量。
 * @param  count 输出数量（0..IDSM_NUM_EVENTS）。
 * @return E_OK 成功；E_NOT_OK 参数错误或未初始化。
 */
Std_ReturnType IdsM_GetEventCount(uint16 *count);

/**
 * @brief  按时间顺序读取一条事件（0 为最早）。
 * @param  index     事件序号，0..count-1。
 * @param  eventId   输出事件号。
 * @param  severity  输出严重级别。
 * @param  timestamp 输出时间戳（毫秒）。
 * @return E_OK 成功；E_NOT_OK 序号越界或参数错误。
 */
Std_ReturnType IdsM_GetEvent(uint16 index, uint16 *eventId, uint8 *severity,
                             uint32 *timestamp);

/**
 * @brief  目标板告警钩子（弱符号），默认实现为空。
 * @param  eventId 触发告警的事件号。
 */
void IdsM_Hal_Alarm(uint16 eventId);

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void IdsM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* IDSM_H */
