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
#include "ComStack_Types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 事件环形缓冲深度。 */
#define IDSM_NUM_EVENTS         ((uint16)32U)
/** @brief 聚合表容量（不同事件号）。 */
#define IDSM_MAX_AGGREGATED     ((uint16)16U)
/** @brief 无效事件号。 */
#define IDSM_EVENT_INVALID      ((uint16)0xFFFFU)
/** @brief 受监控的最大 PDU 数。 */
#define IDSM_MONITOR_MAX_PDU    ((uint8)BSW_CFG_IDSM_MAX_MONITOR_PDU)
/** @brief 默认速率窗口周期数。 */
#define IDSM_RATE_WINDOW_CYCLES ((uint32)100U)
/** @brief 默认每窗口最大报文数。 */
#define IDSM_DEFAULT_RATE_LIMIT ((uint16)20U)

/** @brief 标准安全事件号（与 SecOC 事件号兼容）。 */
#define IDSM_EVENT_MAC_FAIL         ((uint16)0x0101U)
#define IDSM_EVENT_REPLAY_ATTACK    ((uint16)0x0102U)
#define IDSM_EVENT_TX_FAILURE       ((uint16)0x0103U)
#define IDSM_EVENT_ABNORMAL_RATE    ((uint16)0x0110U)
#define IDSM_EVENT_ILLEGAL_ID       ((uint16)0x0111U)
#define IDSM_EVENT_ILLEGAL_DIAG     ((uint16)0x0112U)
#define IDSM_EVENT_BUS_SILENT       ((uint16)0x0113U)
/** @brief 严重安全事件上报 Dem 使用的事件号（0..15）。 */
#define IDSM_DEM_EVENT_SECURITY_ATTACK ((uint16)15U)

/** @brief 严重级别：提示。 */
#define IDSM_SEVERITY_INFO      ((uint8)0U)
/** @brief 严重级别：警告。 */
#define IDSM_SEVERITY_WARNING   ((uint8)1U)
/** @brief 严重级别：重要。 */
#define IDSM_SEVERITY_MAJOR     ((uint8)2U)
/** @brief 严重级别：严重（立即触发告警钩子）。 */
#define IDSM_SEVERITY_CRITICAL  ((uint8)3U)

/* 规范别名（IdsM_EventLevelType）。 */
#define IDSM_LEVEL_INFO         IDSM_SEVERITY_INFO
#define IDSM_LEVEL_WARN         IDSM_SEVERITY_WARNING
#define IDSM_LEVEL_CRITICAL     IDSM_SEVERITY_CRITICAL

/** @brief PDU 监控配置。 */
typedef struct IdsM_MonitorConfigType_tag {
    uint16  maxRate;        /**< 每窗口最大报文数，0 表示不限。 */
    uint16  silenceTimeout; /**< 总线静默超时周期数，0 表示不检测。 */
    boolean allowed;        /**< 是否允许该 PDU ID。 */
} IdsM_MonitorConfigType;

/** @brief IdsM 运行统计。 */
typedef struct IdsM_StatisticsType_tag {
    uint32 TotalEvents;
    uint32 CriticalEvents;
    uint32 AlarmCalls;
    uint32 DemReports;
    uint32 LogRecords;
    uint32 RateEvents;
    uint32 IllegalIdEvents;
    uint32 IllegalDiagEvents;
    uint32 BusSilentEvents;
    uint32 MonitoredPdus;
    uint32 InhibitCalls;
} IdsM_StatisticsType;

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define IDSM_API_INIT               ((uint8)0x00U)
#define IDSM_API_GET_VERSION_INFO   ((uint8)0x01U)
#define IDSM_API_MAIN_FUNCTION      ((uint8)0x02U)
#define IDSM_API_REPORT_EVENT       ((uint8)0x03U)
#define IDSM_API_GET_EVENT_COUNT    ((uint8)0x04U)
#define IDSM_API_GET_EVENT          ((uint8)0x05U)
#define IDSM_API_REPORT_EVENT_EX    ((uint8)0x06U)
#define IDSM_API_GET_EVENT_EX       ((uint8)0x07U)
#define IDSM_API_MONITOR_PDU        ((uint8)0x08U)
#define IDSM_API_MONITOR_DIAG       ((uint8)0x09U)
#define IDSM_API_CONFIGURE_MONITOR  ((uint8)0x0AU)
#define IDSM_API_GET_STATISTICS     ((uint8)0x0BU)
#define IDSM_API_GET_AGGREGATE      ((uint8)0x0CU)
#define IDSM_API_SET_INHIBIT_CONFIG ((uint8)0x0DU)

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

/*==============================================================================
 * 扩展接口（参数事件 / 规则监控 / 统计）
 *============================================================================*/

/** @brief 上报带参数的安全事件（严重事件触发 Dem/Dlt/FiM）。 */
Std_ReturnType IdsM_ReportEventEx(uint16 eventId, uint8 severity,
                                  uint32 param);

/** @brief 按序读取事件（含参数）。 */
Std_ReturnType IdsM_GetEventEx(uint16 index, uint16 *eventId, uint8 *severity,
                               uint32 *param, uint32 *timestamp);

/** @brief PDU 监控：速率超限/非法 ID 检测（由通信回调调用）。 */
void IdsM_MonitorPdu(PduIdType pduId, boolean isTx);

/** @brief 诊断监控：非授权高权限诊断请求触发安全事件。 */
Std_ReturnType IdsM_MonitorDiag(boolean authorized);

/** @brief 配置单个 PDU 的速率/允许列表/静默超时。 */
Std_ReturnType IdsM_ConfigureMonitor(uint8 pduId,
                                     const IdsM_MonitorConfigType *pConfig);

/** @brief 读取运行统计。 */
Std_ReturnType IdsM_GetStatistics(IdsM_StatisticsType *pStatistics);

/** @brief 查询事件聚合计数与最高严重度。 */
Std_ReturnType IdsM_GetAggregate(uint16 eventId, uint16 *count,
                                 uint8 *maxSeverity);

/** @brief 可配置严重事件触发 FiM 功能抑制。 */
Std_ReturnType IdsM_SetInhibitConfig(boolean enable, uint16 fid);

#ifdef __cplusplus
}
#endif

#endif /* IDSM_H */
