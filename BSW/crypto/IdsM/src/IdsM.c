/**
 * @file    IdsM.c
 * @brief   IdsM 实现：事件环形缓冲 + 聚合衰减 + 规则监控 + Dem/Dlt/FiM 联动。
 */

#include "IdsM.h"
#include "Det.h"
#include "Dem.h"
#include "Dlt.h"
#include "FiM.h"

/** @brief 聚合计数衰减周期（主函数调用次数）。 */
#define IDSM_DECAY_CYCLES       ((uint16)100U)

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief 一条安全事件记录。 */
typedef struct IdsM_EventType_tag {
    uint16 eventId;
    uint8  severity;
    uint32 param;
    uint32 timestamp;
} IdsM_EventType;

/** @brief 聚合表项。 */
typedef struct IdsM_AggregateType_tag {
    uint16  eventId;
    uint16  count;
    uint8   maxSeverity;
    boolean used;
} IdsM_AggregateType;

/** @brief 单个 PDU 的监控状态。 */
typedef struct IdsM_MonitorStateType_tag {
    uint16  maxRate;
    uint16  silenceTimeout;
    boolean allowed;
    uint32  windowStartTick;
    uint16  windowCount;
    uint32  lastSeenTick;
    boolean silentReported;
} IdsM_MonitorStateType;

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static IdsM_EventType IdsM_Events[IDSM_NUM_EVENTS];
static IdsM_AggregateType IdsM_Aggregates[IDSM_MAX_AGGREGATED];
static IdsM_MonitorStateType IdsM_Monitors[IDSM_MONITOR_MAX_PDU];
static IdsM_StatisticsType IdsM_Statistics;
static uint16 IdsM_EventHead;
static uint16 IdsM_EventCount;
static uint32 IdsM_Tick;
static uint16 IdsM_DecayTimer;
static boolean IdsM_Initialized;
static boolean IdsM_InhibitEnabled;
static uint16 IdsM_InhibitFid;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define IDSM_WEAK   __attribute__((weak))
#else
#define IDSM_WEAK
#endif

/**
 * @brief  更新聚合表：同事件号累加，新事件占用空槽或淘汰计数最小项。
 */
static void IdsM_UpdateAggregate(uint16 eventId, uint8 severity)
{
    uint16 i;
    uint16 victim = 0U;
    uint16 lowest = 0xFFFFU;

    for (i = 0U; i < IDSM_MAX_AGGREGATED; ++i) {
        if ((IdsM_Aggregates[i].used == TRUE) &&
            (IdsM_Aggregates[i].eventId == eventId)) {
            if (IdsM_Aggregates[i].count < 0xFFFFU) {
                ++IdsM_Aggregates[i].count;
            }
            if (severity > IdsM_Aggregates[i].maxSeverity) {
                IdsM_Aggregates[i].maxSeverity = severity;
            }
            return;
        }
    }

    for (i = 0U; i < IDSM_MAX_AGGREGATED; ++i) {
        if (IdsM_Aggregates[i].used == FALSE) {
            IdsM_Aggregates[i].used = TRUE;
            IdsM_Aggregates[i].eventId = eventId;
            IdsM_Aggregates[i].count = 1U;
            IdsM_Aggregates[i].maxSeverity = severity;
            return;
        }
        if (IdsM_Aggregates[i].count < lowest) {
            lowest = IdsM_Aggregates[i].count;
            victim = i;
        }
    }

    /* 表满：淘汰计数最小的事件。 */
    IdsM_Aggregates[victim].eventId = eventId;
    IdsM_Aggregates[victim].count = 1U;
    IdsM_Aggregates[victim].maxSeverity = severity;
    IdsM_Aggregates[victim].used = TRUE;
}

/**
 * @brief  推送一条事件到环形缓冲。
 */
static void IdsM_PushEvent(uint16 eventId, uint8 severity, uint32 param,
                           uint32 timestamp)
{
    IdsM_Events[IdsM_EventHead].eventId = eventId;
    IdsM_Events[IdsM_EventHead].severity = severity;
    IdsM_Events[IdsM_EventHead].param = param;
    IdsM_Events[IdsM_EventHead].timestamp = timestamp;

    IdsM_EventHead = (uint16)((IdsM_EventHead + 1U) % IDSM_NUM_EVENTS);
    if (IdsM_EventCount < IDSM_NUM_EVENTS) {
        ++IdsM_EventCount;
    }
}

/**
 * @brief  映射到 Dlt 严重级别。
 */
static uint8 IdsM_MapDltSeverity(uint8 severity)
{
    if (severity == IDSM_SEVERITY_CRITICAL) {
        return DLT_SEVERITY_FATAL;
    }
    if (severity == IDSM_SEVERITY_MAJOR) {
        return DLT_SEVERITY_ERROR;
    }
    if (severity == IDSM_SEVERITY_WARNING) {
        return DLT_SEVERITY_WARN;
    }
    return DLT_SEVERITY_INFO;
}

/**
 * @brief  事件读取内部实现。
 */
static Std_ReturnType IdsM_GetEventInternal(uint16 index, uint16 *eventId,
                                            uint8 *severity, uint32 *param,
                                            uint32 *timestamp, uint8 apiId)
{
    uint16 position;

    if ((eventId == NULL_PTR) || (severity == NULL_PTR) ||
        (param == NULL_PTR) || (timestamp == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, apiId, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, apiId, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (index >= IdsM_EventCount) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, apiId, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    /* 最旧事件位于 head - count 处，index 0 表示最早。 */
    position = (uint16)((IdsM_EventHead + IDSM_NUM_EVENTS - IdsM_EventCount +
                         index) % IDSM_NUM_EVENTS);

    *eventId = IdsM_Events[position].eventId;
    *severity = IdsM_Events[position].severity;
    *param = IdsM_Events[position].param;
    *timestamp = IdsM_Events[position].timestamp;
    return E_OK;
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

IDSM_WEAK void IdsM_Hal_Alarm(uint16 eventId)
{
    /* 主机默认实现：目标板可覆盖为告警灯/安全日志/OTA 上报。 */
    (void)eventId;
}

void IdsM_Init(void)
{
    uint16 i;

    for (i = 0U; i < IDSM_NUM_EVENTS; ++i) {
        IdsM_Events[i].eventId = IDSM_EVENT_INVALID;
        IdsM_Events[i].severity = IDSM_SEVERITY_INFO;
        IdsM_Events[i].param = 0U;
        IdsM_Events[i].timestamp = 0U;
    }
    for (i = 0U; i < IDSM_MAX_AGGREGATED; ++i) {
        IdsM_Aggregates[i].eventId = IDSM_EVENT_INVALID;
        IdsM_Aggregates[i].count = 0U;
        IdsM_Aggregates[i].maxSeverity = IDSM_SEVERITY_INFO;
        IdsM_Aggregates[i].used = FALSE;
    }
    for (i = 0U; i < (uint16)IDSM_MONITOR_MAX_PDU; ++i) {
        IdsM_Monitors[i].maxRate = IDSM_DEFAULT_RATE_LIMIT;
        IdsM_Monitors[i].silenceTimeout = 0U;
        IdsM_Monitors[i].allowed = TRUE;
        IdsM_Monitors[i].windowStartTick = 0U;
        IdsM_Monitors[i].windowCount = 0U;
        IdsM_Monitors[i].lastSeenTick = 0U;
        IdsM_Monitors[i].silentReported = FALSE;
    }
    for (i = 0U; i < (uint16)sizeof(IdsM_Statistics); ++i) {
        ((uint8 *)&IdsM_Statistics)[i] = 0U;
    }
    IdsM_EventHead = 0U;
    IdsM_EventCount = 0U;
    IdsM_Tick = 0U;
    IdsM_DecayTimer = 0U;
    IdsM_InhibitEnabled = FALSE;
    IdsM_InhibitFid = 0U;
    IdsM_Initialized = TRUE;
}

void IdsM_MainFunction(void)
{
    uint16 i;

    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_MAIN_FUNCTION,
                       BSW_E_PARAM_UNINIT);
        return;
    }

    ++IdsM_Tick;

    /* 总线静默监控：超过配置周期未收到报文触发一次事件。 */
    for (i = 0U; i < (uint16)IDSM_MONITOR_MAX_PDU; ++i) {
        if ((IdsM_Monitors[i].silenceTimeout != 0U) &&
            (IdsM_Monitors[i].silentReported == FALSE) &&
            ((IdsM_Tick - IdsM_Monitors[i].lastSeenTick) >=
             (uint32)IdsM_Monitors[i].silenceTimeout)) {
            IdsM_Monitors[i].silentReported = TRUE;
            ++IdsM_Statistics.BusSilentEvents;
            (void)IdsM_ReportEventEx(IDSM_EVENT_BUS_SILENT,
                                     IDSM_SEVERITY_MAJOR, (uint32)i);
        }
    }

    ++IdsM_DecayTimer;
    if (IdsM_DecayTimer < IDSM_DECAY_CYCLES) {
        return;
    }
    IdsM_DecayTimer = 0U;

    /* 聚合计数周期性衰减，避免历史事件永久占用聚合表。 */
    for (i = 0U; i < IDSM_MAX_AGGREGATED; ++i) {
        if (IdsM_Aggregates[i].used == FALSE) {
            continue;
        }
        IdsM_Aggregates[i].count = (uint16)(IdsM_Aggregates[i].count >> 1U);
        if (IdsM_Aggregates[i].count == 0U) {
            IdsM_Aggregates[i].used = FALSE;
            IdsM_Aggregates[i].eventId = IDSM_EVENT_INVALID;
            IdsM_Aggregates[i].maxSeverity = IDSM_SEVERITY_INFO;
        }
    }
}

Std_ReturnType IdsM_ReportEventEx(uint16 eventId, uint8 severity,
                                  uint32 param)
{
    uint32 timestamp;
    Std_ReturnType result;

    if (severity > IDSM_SEVERITY_CRITICAL) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_REPORT_EVENT_EX,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (eventId == IDSM_EVENT_INVALID) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_REPORT_EVENT_EX,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_REPORT_EVENT_EX,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    timestamp = IdsM_Tick * (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;
    ++IdsM_Statistics.TotalEvents;
    IdsM_PushEvent(eventId, severity, param, timestamp);
    IdsM_UpdateAggregate(eventId, severity);

    if (severity >= IDSM_SEVERITY_CRITICAL) {
        ++IdsM_Statistics.CriticalEvents;
        ++IdsM_Statistics.AlarmCalls;
        IdsM_Hal_Alarm(eventId);
        if (Dem_IsInitialized() == TRUE) {
            result = Dem_ReportErrorStatus(IDSM_DEM_EVENT_SECURITY_ATTACK,
                                           DEM_EVENT_STATUS_FAILED);
            if (result == E_OK) {
                ++IdsM_Statistics.DemReports;
            }
        }
        if (IdsM_InhibitEnabled == TRUE) {
            if (FiM_SetFunctionPermission(IdsM_InhibitFid, FALSE) == E_OK) {
                ++IdsM_Statistics.InhibitCalls;
            }
        }
    }

    if (Dlt_IsInitialized() == TRUE) {
        if (Dlt_SendLogLevel(eventId, IdsM_MapDltSeverity(severity), param)
            == E_OK) {
            ++IdsM_Statistics.LogRecords;
        }
    }
    return E_OK;
}

Std_ReturnType IdsM_ReportEvent(uint16 eventId, uint8 severity)
{
    return IdsM_ReportEventEx(eventId, severity, 0U);
}

Std_ReturnType IdsM_GetEventCount(uint16 *count)
{
    if (count == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_GET_EVENT_COUNT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_GET_EVENT_COUNT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    *count = IdsM_EventCount;
    return E_OK;
}

Std_ReturnType IdsM_GetEvent(uint16 index, uint16 *eventId, uint8 *severity,
                             uint32 *timestamp)
{
    uint32 param = 0U;

    return IdsM_GetEventInternal(index, eventId, severity, &param, timestamp,
                                 IDSM_API_GET_EVENT);
}

Std_ReturnType IdsM_GetEventEx(uint16 index, uint16 *eventId, uint8 *severity,
                               uint32 *param, uint32 *timestamp)
{
    return IdsM_GetEventInternal(index, eventId, severity, param, timestamp,
                                 IDSM_API_GET_EVENT_EX);
}

void IdsM_MonitorPdu(PduIdType pduId, boolean isTx)
{
    IdsM_MonitorStateType *mon;

    (void)isTx;
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_MONITOR_PDU,
                       BSW_E_PARAM_UNINIT);
        return;
    }
    if (pduId >= (PduIdType)IDSM_MONITOR_MAX_PDU) {
        ++IdsM_Statistics.IllegalIdEvents;
        (void)IdsM_ReportEventEx(IDSM_EVENT_ILLEGAL_ID,
                                 IDSM_SEVERITY_WARNING, (uint32)pduId);
        return;
    }
    mon = &IdsM_Monitors[pduId];
    if (mon->allowed == FALSE) {
        ++IdsM_Statistics.IllegalIdEvents;
        (void)IdsM_ReportEventEx(IDSM_EVENT_ILLEGAL_ID,
                                 IDSM_SEVERITY_WARNING, (uint32)pduId);
        return;
    }

    ++IdsM_Statistics.MonitoredPdus;
    mon->lastSeenTick = IdsM_Tick;
    mon->silentReported = FALSE;

    if ((IdsM_Tick - mon->windowStartTick) >= IDSM_RATE_WINDOW_CYCLES) {
        mon->windowStartTick = IdsM_Tick;
        mon->windowCount = 0U;
    }
    ++mon->windowCount;
    if ((mon->maxRate != 0U) && (mon->windowCount > mon->maxRate)) {
        mon->windowCount = 0U;
        mon->windowStartTick = IdsM_Tick;
        ++IdsM_Statistics.RateEvents;
        (void)IdsM_ReportEventEx(IDSM_EVENT_ABNORMAL_RATE,
                                 IDSM_SEVERITY_MAJOR, (uint32)pduId);
    }
}

Std_ReturnType IdsM_MonitorDiag(boolean authorized)
{
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_MONITOR_DIAG,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (authorized == TRUE) {
        return E_OK;
    }
    ++IdsM_Statistics.IllegalDiagEvents;
    return IdsM_ReportEventEx(IDSM_EVENT_ILLEGAL_DIAG,
                              IDSM_SEVERITY_CRITICAL, 0U);
}

Std_ReturnType IdsM_ConfigureMonitor(uint8 pduId,
                                     const IdsM_MonitorConfigType *pConfig)
{
    IdsM_MonitorStateType *mon;

    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_CONFIGURE_MONITOR,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_CONFIGURE_MONITOR,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (pduId >= IDSM_MONITOR_MAX_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_CONFIGURE_MONITOR,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    mon = &IdsM_Monitors[pduId];
    mon->maxRate = pConfig->maxRate;
    mon->silenceTimeout = pConfig->silenceTimeout;
    mon->allowed = pConfig->allowed;
    mon->windowStartTick = IdsM_Tick;
    mon->windowCount = 0U;
    mon->lastSeenTick = IdsM_Tick;
    mon->silentReported = FALSE;
    return E_OK;
}

Std_ReturnType IdsM_GetStatistics(IdsM_StatisticsType *pStatistics)
{
    if (pStatistics == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_GET_STATISTICS,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *pStatistics = IdsM_Statistics;
    return E_OK;
}

Std_ReturnType IdsM_GetAggregate(uint16 eventId, uint16 *count,
                                 uint8 *maxSeverity)
{
    uint16 i;

    if ((count == NULL_PTR) || (maxSeverity == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_GET_AGGREGATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_GET_AGGREGATE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    for (i = 0U; i < IDSM_MAX_AGGREGATED; ++i) {
        if ((IdsM_Aggregates[i].used == TRUE) &&
            (IdsM_Aggregates[i].eventId == eventId)) {
            *count = IdsM_Aggregates[i].count;
            *maxSeverity = IdsM_Aggregates[i].maxSeverity;
            return E_OK;
        }
    }
    *count = 0U;
    *maxSeverity = IDSM_SEVERITY_INFO;
    return E_OK;
}

Std_ReturnType IdsM_SetInhibitConfig(boolean enable, uint16 fid)
{
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_SET_INHIBIT_CONFIG,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (fid >= (uint16)FIM_NUM_FUNCTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_SET_INHIBIT_CONFIG,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    IdsM_InhibitEnabled = enable;
    IdsM_InhibitFid = fid;
    return E_OK;
}

void IdsM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }

    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_IDSM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
