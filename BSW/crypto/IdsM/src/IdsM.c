/**
 * @file    IdsM.c
 * @brief   IdsM 实现：事件环形缓冲 + 聚合衰减 + 弱符号告警钩子。
 */

#include "IdsM.h"
#include "Det.h"

/** @brief 聚合计数衰减周期（主函数调用次数）。 */
#define IDSM_DECAY_CYCLES       ((uint16)100U)

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief 一条安全事件记录。 */
typedef struct IdsM_EventType_tag {
    uint16 eventId;
    uint8  severity;
    uint32 timestamp;
} IdsM_EventType;

/** @brief 聚合表项。 */
typedef struct IdsM_AggregateType_tag {
    uint16  eventId;
    uint16  count;
    uint8   maxSeverity;
    boolean used;
} IdsM_AggregateType;

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static IdsM_EventType IdsM_Events[IDSM_NUM_EVENTS];
static IdsM_AggregateType IdsM_Aggregates[IDSM_MAX_AGGREGATED];
static uint16 IdsM_EventHead;
static uint16 IdsM_EventCount;
static uint32 IdsM_Tick;
static uint16 IdsM_DecayTimer;
static boolean IdsM_Initialized;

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
static void IdsM_PushEvent(uint16 eventId, uint8 severity, uint32 timestamp)
{
    IdsM_Events[IdsM_EventHead].eventId = eventId;
    IdsM_Events[IdsM_EventHead].severity = severity;
    IdsM_Events[IdsM_EventHead].timestamp = timestamp;

    IdsM_EventHead = (uint16)((IdsM_EventHead + 1U) % IDSM_NUM_EVENTS);
    if (IdsM_EventCount < IDSM_NUM_EVENTS) {
        ++IdsM_EventCount;
    }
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
        IdsM_Events[i].timestamp = 0U;
    }
    for (i = 0U; i < IDSM_MAX_AGGREGATED; ++i) {
        IdsM_Aggregates[i].eventId = IDSM_EVENT_INVALID;
        IdsM_Aggregates[i].count = 0U;
        IdsM_Aggregates[i].maxSeverity = IDSM_SEVERITY_INFO;
        IdsM_Aggregates[i].used = FALSE;
    }
    IdsM_EventHead = 0U;
    IdsM_EventCount = 0U;
    IdsM_Tick = 0U;
    IdsM_DecayTimer = 0U;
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

Std_ReturnType IdsM_ReportEvent(uint16 eventId, uint8 severity)
{
    uint32 timestamp;

    if (severity > IDSM_SEVERITY_CRITICAL) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_REPORT_EVENT,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_REPORT_EVENT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    timestamp = IdsM_Tick * (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;

    IdsM_PushEvent(eventId, severity, timestamp);
    IdsM_UpdateAggregate(eventId, severity);

    if (severity == IDSM_SEVERITY_CRITICAL) {
        IdsM_Hal_Alarm(eventId);
    }
    return E_OK;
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
    uint16 position;

    if ((eventId == NULL_PTR) || (severity == NULL_PTR) ||
        (timestamp == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_GET_EVENT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (IdsM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_GET_EVENT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (index >= IdsM_EventCount) {
        BSW_DET_REPORT(BSW_MODULE_ID_IDSM, IDSM_API_GET_EVENT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    /* 最旧事件位于 head - count 处，index 0 表示最早。 */
    position = (uint16)((IdsM_EventHead + IDSM_NUM_EVENTS - IdsM_EventCount +
                         index) % IDSM_NUM_EVENTS);

    *eventId = IdsM_Events[position].eventId;
    *severity = IdsM_Events[position].severity;
    *timestamp = IdsM_Events[position].timestamp;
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
