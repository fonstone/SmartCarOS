/**
 * @file    Scm.c
 * @brief   Scm 实现：CPU 负载、任务/ISR 执行统计、栈监控、调度指标、
 *          Dlt/Dem 告警联动、NvM 峰值持久化与 XCP 只读指标区。
 */

#include "Scm.h"
#include "Det.h"
#include "Dfs.h"
#include "Dlt.h"
#include "Dem.h"
#include "Xcp.h"

/*==============================================================================
 * 内部常量
 *============================================================================*/
#define SCM_NV_MAGIC                ((uint32)0x53434D31UL) /* 'SCM1' */
#define SCM_NV_VERSION              ((uint32)1UL)
#define SCM_NV_OFF_MAGIC            ((uint16)0U)
#define SCM_NV_OFF_VERSION          ((uint16)4U)
#define SCM_NV_OFF_CPU_PEAK         ((uint16)8U)
#define SCM_NV_OFF_ISR_STACK_PEAK   ((uint16)12U)
#define SCM_NV_OFF_ISR_NEST         ((uint16)16U)
#define SCM_NV_OFF_ISR_MAX_US       ((uint16)20U)
#define SCM_NV_OFF_TASK_STACK_BASE  ((uint16)24U)
#define SCM_NV_OFF_TASK_MAX_BASE    ((uint16)32U)
#define SCM_NV_OFF_FAULTS_BASE      ((uint16)64U)
#define SCM_NV_OFF_DFX_BASE         ((uint16)84U)
#define SCM_NV_OFF_CHECKSUM         ((uint16)120U)
#define SCM_NV_USED_LEN             ((uint16)124U)

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief ISR 嵌套栈条目。 */
typedef struct Scm_IsrStackEntryType_tag {
    uint8   irqId;
    uint32  startTimeUs;
    boolean used;
} Scm_IsrStackEntryType;

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static boolean Scm_Initialized;
static Scm_ConfigType Scm_Config;
static Scm_StatisticsType Scm_Statistics;
static Scm_TaskStatType Scm_Tasks[SCM_MAX_TASK];
static Scm_IsrStatType Scm_Isrs[SCM_MAX_IRQ];
static Scm_IsrStackEntryType Scm_IsrStack[SCM_MAX_ISR_NESTING];
static uint8   Scm_IsrStackDepth;

static uint32  Scm_LastTotalTicks;
static uint32  Scm_LastIdleTicks;
static uint32  Scm_LastContextSwitches;
static uint32  Scm_LastPreemptions;
static uint32  Scm_LastPriorityInversions;
static uint32  Scm_LastIsrHalCounts[SCM_MAX_IRQ];
static uint32  Scm_HookTotalTicks;
static uint32  Scm_HookIdleTicks;
static uint32  Scm_LastHookTotalTicks;
static uint32  Scm_LastHookIdleTicks;
static boolean Scm_HookTicksActive;

static uint8   Scm_PerfIndex;
static uint8   Scm_PerfCount;
static uint32  Scm_PerfSamples[SCM_PERF_SAMPLE_COUNT];
static uint32  Scm_HalHostStep;
static uint32  Scm_HalSchedStep;
static uint32  Scm_HalHostTimeUs;

static uint8   Scm_NvDefaultImage[SCM_NV_IMAGE_SIZE];
static uint8   Scm_NvWorkImage[SCM_NV_IMAGE_SIZE];
static boolean Scm_NvDirty;
static boolean Scm_OverloadReported;
static uint8   Scm_OverloadHold;
static uint16  Scm_LogTimer;
static boolean Scm_TaskStackAlarm[SCM_MAX_TASK];
static boolean Scm_IsrStackAlarm;
static boolean Scm_TaskOvertimeAlarm[SCM_MAX_TASK];
static boolean Scm_IsrOvertimeAlarm[SCM_MAX_IRQ];
static Scm_DfxStatusType Scm_DfxStatus;
static uint8 Scm_DfxSnapshot[SCM_DFX_SNAPSHOT_MAX_SIZE];

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define SCM_WEAK    __attribute__((weak))
#else
#define SCM_WEAK
#endif

/**
 * @brief  小端读写辅助。
 */
static void Scm_WriteU32(uint8 *dst, uint32 value)
{
    dst[0] = (uint8)(value & 0xFFU);
    dst[1] = (uint8)((value >> 8U) & 0xFFU);
    dst[2] = (uint8)((value >> 16U) & 0xFFU);
    dst[3] = (uint8)((value >> 24U) & 0xFFU);
}

static uint32 Scm_ReadU32(const uint8 *src)
{
    return ((uint32)src[0]) |
           ((uint32)src[1] << 8U) |
           ((uint32)src[2] << 16U) |
           ((uint32)src[3] << 24U);
}

static void Scm_MemZero(uint8 *dst, uint32 length)
{
    uint32 i;

    for (i = 0U; i < length; ++i) {
        dst[i] = 0U;
    }
}

static void Scm_MemCopy(uint8 *dst, const uint8 *src, uint32 length)
{
    uint32 i;

    for (i = 0U; i < length; ++i) {
        dst[i] = src[i];
    }
}

/*==============================================================================
 * HAL 默认实现（主机确定性模拟）
 *============================================================================*/

SCM_WEAK uint32 Scm_Hal_GetTotalTicks(void)
{
    ++Scm_HalHostStep;
    return Scm_HalHostStep * (uint32)1000U;
}

SCM_WEAK uint32 Scm_Hal_GetIdleTicks(void)
{
    return Scm_HalHostStep * (uint32)700U;
}

SCM_WEAK uint32 Scm_Hal_GetIsrCount(uint8 irqId)
{
    return (Scm_HalHostStep / (uint32)8U) + (uint32)irqId;
}

SCM_WEAK uint32 Scm_Hal_GetTaskStackUsage(uint8 taskId)
{
    return (uint32)64U + ((uint32)taskId * (uint32)32U);
}

SCM_WEAK uint32 Scm_Hal_GetContextSwitchCount(void)
{
    ++Scm_HalSchedStep;
    return Scm_HalSchedStep;
}

SCM_WEAK uint32 Scm_Hal_GetReadyQueueMax(void)
{
    return Scm_HalSchedStep % (uint32)5U;
}

SCM_WEAK uint32 Scm_Hal_GetTimeUs(void)
{
    Scm_HalHostTimeUs += (uint32)100U;
    return Scm_HalHostTimeUs;
}

SCM_WEAK uint32 Scm_Hal_GetTaskStackSize(uint8 taskId)
{
    (void)taskId;
    return (uint32)512U;
}

SCM_WEAK uint32 Scm_Hal_GetIsrStackUsageBytes(void)
{
    return (uint32)64U;
}

SCM_WEAK uint32 Scm_Hal_GetIsrStackSize(void)
{
    return (uint32)256U;
}

SCM_WEAK uint32 Scm_Hal_GetPreemptionCount(void)
{
    return Scm_HalSchedStep / (uint32)3U;
}

SCM_WEAK uint32 Scm_Hal_GetMaxScheduleLatencyUs(void)
{
    return (Scm_HalSchedStep % (uint32)7U) * (uint32)5U;
}

SCM_WEAK uint32 Scm_Hal_GetPriorityInversionCount(void)
{
    return Scm_HalSchedStep / (uint32)5U;
}

SCM_WEAK Std_ReturnType Scm_Hal_NvRead(uint8 *pBuffer, uint16 Length)
{
    if ((pBuffer == NULL_PTR) || (Length != SCM_NV_IMAGE_SIZE)) {
        return E_NOT_OK;
    }
    Scm_MemCopy(pBuffer, Scm_NvDefaultImage, (uint32)Length);
    return E_OK;
}

SCM_WEAK Std_ReturnType Scm_Hal_NvWrite(const uint8 *pBuffer, uint16 Length)
{
    if ((pBuffer == NULL_PTR) || (Length != SCM_NV_IMAGE_SIZE)) {
        return E_NOT_OK;
    }
    Scm_MemCopy(Scm_NvDefaultImage, pBuffer, (uint32)Length);
    return E_OK;
}

/*==============================================================================
 * 内部辅助
 *============================================================================*/

/**
 * @brief  更新日志输出并计数（Dlt 未初始化时静默）。
 */
static void Scm_LogEvent(uint16 eventId, uint32 value)
{
    if (Dlt_IsInitialized() == TRUE) {
        if (Dlt_SendLog(eventId, value) == E_OK) {
            ++Scm_Statistics.DltReports;
        }
    }
}

/**
 * @brief  更新 Dem 事件（Dem 未初始化时静默）。
 */
static void Scm_DemReport(uint16 eventId, boolean failed)
{
    if (Dem_IsInitialized() == TRUE) {
        (void)Dem_ReportErrorStatus(
            eventId,
            (failed == TRUE) ? DEM_EVENT_STATUS_FAILED
                             : DEM_EVENT_STATUS_PASSED);
    }
}

/**
 * @brief  同步单任务统计到可观测映像。
 */
static void Scm_SyncTaskMetrics(uint8 taskId)
{
    Scm_Statistics.TaskActivateCnt[taskId] =
        Scm_Tasks[taskId].ActivateCnt;
    Scm_Statistics.TaskTotalExecTimeUs[taskId] =
        Scm_Tasks[taskId].TotalExecTimeUs;
    Scm_Statistics.TaskMaxExecTimeUs[taskId] =
        Scm_Tasks[taskId].MaxExecTimeUs;
    Scm_Statistics.TaskBlockedTimeUs[taskId] =
        Scm_Tasks[taskId].BlockedTimeUs;
}

/**
 * @brief  同步单 ISR 统计到可观测映像。
 */
static void Scm_SyncIsrMetrics(uint8 irqId)
{
    Scm_Statistics.IsrTriggerCnt[irqId] =
        Scm_Isrs[irqId].TriggerCount;
    Scm_Statistics.IsrMaxExecTimeUs[irqId] =
        Scm_Isrs[irqId].MaxExecTimeUs;
}

/**
 * @brief  同步全部任务/ISR 统计到可观测映像。
 */
static void Scm_RefreshMetrics(void)
{
    uint8 i;

    for (i = 0U; i < SCM_MAX_TASK; ++i) {
        Scm_SyncTaskMetrics(i);
    }
    for (i = 0U; i < SCM_MAX_IRQ; ++i) {
        Scm_SyncIsrMetrics(i);
    }
}

/**
 * @brief  复位运行态统计、队列与钩子累积（不触碰 HAL 基线）。
 */
static void Scm_ResetRuntime(void)
{
    uint8 i;

    Scm_MemZero((uint8 *)&Scm_Statistics, (uint32)sizeof(Scm_Statistics));
    Scm_MemZero((uint8 *)&Scm_DfxStatus, (uint32)sizeof(Scm_DfxStatus));
    Scm_MemZero(Scm_DfxSnapshot, (uint32)SCM_DFX_SNAPSHOT_MAX_SIZE);
    for (i = 0U; i < SCM_MAX_TASK; ++i) {
        Scm_MemZero((uint8 *)&Scm_Tasks[i], (uint32)sizeof(Scm_Tasks[i]));
        Scm_PerfSamples[i] = 0U;
        Scm_TaskStackAlarm[i] = FALSE;
        Scm_TaskOvertimeAlarm[i] = FALSE;
    }
    for (i = 0U; i < SCM_MAX_IRQ; ++i) {
        Scm_MemZero((uint8 *)&Scm_Isrs[i], (uint32)sizeof(Scm_Isrs[i]));
        Scm_LastIsrHalCounts[i] = 0U;
        Scm_IsrOvertimeAlarm[i] = FALSE;
    }
    for (i = 0U; i < SCM_MAX_ISR_NESTING; ++i) {
        Scm_IsrStack[i].irqId = 0U;
        Scm_IsrStack[i].startTimeUs = 0U;
        Scm_IsrStack[i].used = FALSE;
    }
    Scm_IsrStackDepth = 0U;
    Scm_LastTotalTicks = 0U;
    Scm_LastIdleTicks = 0U;
    Scm_LastContextSwitches = 0U;
    Scm_LastPreemptions = 0U;
    Scm_LastPriorityInversions = 0U;
    Scm_HookTotalTicks = 0U;
    Scm_HookIdleTicks = 0U;
    Scm_LastHookTotalTicks = 0U;
    Scm_LastHookIdleTicks = 0U;
    Scm_HookTicksActive = FALSE;
    Scm_PerfIndex = 0U;
    Scm_PerfCount = 0U;
    Scm_NvDirty = FALSE;
    Scm_OverloadReported = FALSE;
    Scm_OverloadHold = 0U;
    Scm_LogTimer = 0U;
    Scm_IsrStackAlarm = FALSE;
}

/**
 * @brief  NV 映像校验和（简单字节累加，仅用于掉电完整性检测）。
 */
static uint32 Scm_NvChecksum(const uint8 *image, uint16 length)
{
    uint32 sum = 0U;
    uint16 i;

    for (i = 0U; i < length; ++i) {
        sum += (uint32)image[i];
    }
    return sum;
}

/**
 * @brief  序列化峰值与故障计数到 NV 映像。
 */
static void Scm_NvSerialize(uint8 *image)
{
    uint8 i;

    Scm_MemZero(image, (uint32)SCM_NV_IMAGE_SIZE);
    Scm_WriteU32(&image[SCM_NV_OFF_MAGIC], SCM_NV_MAGIC);
    Scm_WriteU32(&image[SCM_NV_OFF_VERSION], SCM_NV_VERSION);
    Scm_WriteU32(&image[SCM_NV_OFF_CPU_PEAK],
                 Scm_Statistics.CpuLoadPeakPermill);
    Scm_WriteU32(&image[SCM_NV_OFF_ISR_STACK_PEAK],
                 (uint32)Scm_Statistics.IsrStackPeakPercent);
    Scm_WriteU32(&image[SCM_NV_OFF_ISR_NEST],
                 (uint32)Scm_Statistics.IsrMaxNestingDepth);
    Scm_WriteU32(&image[SCM_NV_OFF_ISR_MAX_US],
                 Scm_Statistics.IsrMaxTimeUs);
    for (i = 0U; i < SCM_MAX_TASK; ++i) {
        image[SCM_NV_OFF_TASK_STACK_BASE + i] =
            Scm_Statistics.TaskStackPeakPercent[i];
        Scm_WriteU32(&image[SCM_NV_OFF_TASK_MAX_BASE + ((uint16)i * 4U)],
                     Scm_Statistics.TaskMaxExecTimeUs[i]);
    }
    Scm_WriteU32(&image[SCM_NV_OFF_FAULTS_BASE + 0U],
                 Scm_Statistics.CpuOverloadFaults);
    Scm_WriteU32(&image[SCM_NV_OFF_FAULTS_BASE + 4U],
                 Scm_Statistics.StackOverflowFaults);
    Scm_WriteU32(&image[SCM_NV_OFF_FAULTS_BASE + 8U],
                 Scm_Statistics.TaskOvertimeFaults);
    Scm_WriteU32(&image[SCM_NV_OFF_FAULTS_BASE + 12U],
                 Scm_Statistics.IsrOvertimeFaults);
    Scm_WriteU32(&image[SCM_NV_OFF_DFX_BASE + 0U],
                 Scm_DfxStatus.ProtectionErrorCount);
    Scm_WriteU32(&image[SCM_NV_OFF_DFX_BASE + 4U],
                 Scm_DfxStatus.DfxEventCount);
    Scm_WriteU32(&image[SCM_NV_OFF_DFX_BASE + 8U],
                 Scm_DfxStatus.LastErrorCode);
    Scm_WriteU32(&image[SCM_NV_OFF_DFX_BASE + 12U],
                 Scm_DfxStatus.LastErrorParam);
    Scm_WriteU32(&image[SCM_NV_OFF_DFX_BASE + 16U],
                 Scm_DfxStatus.LastErrorTask);
    Scm_WriteU32(&image[SCM_NV_OFF_DFX_BASE + 20U],
                 Scm_DfxStatus.LastErrorTimestamp);
    Scm_WriteU32(&image[SCM_NV_OFF_DFX_BASE + 24U],
                 Scm_DfxStatus.LastSnapshotChecksum);
    Scm_WriteU32(&image[SCM_NV_OFF_DFX_BASE + 28U],
                 Scm_DfxStatus.LastSnapshotLength);
    Scm_WriteU32(&image[SCM_NV_OFF_DFX_BASE + 32U],
                 Scm_DfxStatus.DfxReports);
    Scm_WriteU32(&image[SCM_NV_OFF_CHECKSUM],
                 Scm_NvChecksum(image, SCM_NV_OFF_CHECKSUM));
}

/**
 * @brief  从 NV 映像恢复峰值与故障计数。
 */
static boolean Scm_NvDeserialize(const uint8 *image)
{
    uint8 i;

    if ((Scm_ReadU32(&image[SCM_NV_OFF_MAGIC]) != SCM_NV_MAGIC) ||
        (Scm_ReadU32(&image[SCM_NV_OFF_VERSION]) != SCM_NV_VERSION)) {
        return FALSE;
    }
    if (Scm_ReadU32(&image[SCM_NV_OFF_CHECKSUM]) !=
        Scm_NvChecksum(image, SCM_NV_OFF_CHECKSUM)) {
        return FALSE;
    }
    Scm_Statistics.CpuLoadPeakPermill =
        Scm_ReadU32(&image[SCM_NV_OFF_CPU_PEAK]);
    Scm_Statistics.IsrStackPeakPercent =
        (uint8)Scm_ReadU32(&image[SCM_NV_OFF_ISR_STACK_PEAK]);
    Scm_Statistics.IsrMaxNestingDepth =
        (uint8)Scm_ReadU32(&image[SCM_NV_OFF_ISR_NEST]);
    Scm_Statistics.IsrMaxTimeUs =
        Scm_ReadU32(&image[SCM_NV_OFF_ISR_MAX_US]);
    for (i = 0U; i < SCM_MAX_TASK; ++i) {
        Scm_Statistics.TaskStackPeakPercent[i] =
            image[SCM_NV_OFF_TASK_STACK_BASE + i];
        Scm_Statistics.TaskMaxExecTimeUs[i] =
            Scm_ReadU32(&image[SCM_NV_OFF_TASK_MAX_BASE +
                               ((uint16)i * 4U)]);
        Scm_Tasks[i].MaxExecTimeUs =
            Scm_Statistics.TaskMaxExecTimeUs[i];
    }
    Scm_Statistics.CpuOverloadFaults =
        Scm_ReadU32(&image[SCM_NV_OFF_FAULTS_BASE + 0U]);
    Scm_Statistics.StackOverflowFaults =
        Scm_ReadU32(&image[SCM_NV_OFF_FAULTS_BASE + 4U]);
    Scm_Statistics.TaskOvertimeFaults =
        Scm_ReadU32(&image[SCM_NV_OFF_FAULTS_BASE + 8U]);
    Scm_Statistics.IsrOvertimeFaults =
        Scm_ReadU32(&image[SCM_NV_OFF_FAULTS_BASE + 12U]);
    Scm_DfxStatus.ProtectionErrorCount =
        Scm_ReadU32(&image[SCM_NV_OFF_DFX_BASE + 0U]);
    Scm_DfxStatus.DfxEventCount =
        Scm_ReadU32(&image[SCM_NV_OFF_DFX_BASE + 4U]);
    Scm_DfxStatus.LastErrorCode =
        Scm_ReadU32(&image[SCM_NV_OFF_DFX_BASE + 8U]);
    Scm_DfxStatus.LastErrorParam =
        Scm_ReadU32(&image[SCM_NV_OFF_DFX_BASE + 12U]);
    Scm_DfxStatus.LastErrorTask =
        Scm_ReadU32(&image[SCM_NV_OFF_DFX_BASE + 16U]);
    Scm_DfxStatus.LastErrorTimestamp =
        Scm_ReadU32(&image[SCM_NV_OFF_DFX_BASE + 20U]);
    Scm_DfxStatus.LastSnapshotChecksum =
        Scm_ReadU32(&image[SCM_NV_OFF_DFX_BASE + 24U]);
    Scm_DfxStatus.LastSnapshotLength =
        Scm_ReadU32(&image[SCM_NV_OFF_DFX_BASE + 28U]);
    Scm_DfxStatus.DfxReports =
        Scm_ReadU32(&image[SCM_NV_OFF_DFX_BASE + 32U]);
    return TRUE;
}

/**
 * @brief  计算使用率百分比（0..255）。
 */
static uint8 Scm_UsagePercent(uint32 usage, uint32 size)
{
    uint32 percent;

    if (size == 0U) {
        return 0U;
    }
    percent = (uint32)(((uint64)usage * (uint64)100U) / (uint64)size);
    if (percent > 255U) {
        percent = 255U;
    }
    return (uint8)percent;
}

/*==============================================================================
 * 初始化与主函数
 *============================================================================*/

void Scm_Init(void)
{
    uint8 i;

    Scm_Initialized = FALSE;
    Scm_Config.CpuLoadThrPermill = SCM_DEFAULT_CPU_LOAD_THR_PERMILL;
    Scm_Config.StackUsageThrPercent = SCM_DEFAULT_STACK_THR_PERCENT;
    Scm_Config.IsrMaxTimeThrUs = SCM_DEFAULT_ISR_MAX_TIME_US;
    Scm_Config.TaskMaxTimeThrUs = SCM_DEFAULT_TASK_MAX_TIME_US;
    Scm_Config.PeriodicLogCycles = SCM_DEFAULT_PERIODIC_LOG_CYCLES;
    Scm_ResetRuntime();

    /* 恢复持久化的峰值与故障次数。 */
    if (Scm_Hal_NvRead(Scm_NvWorkImage, SCM_NV_IMAGE_SIZE) == E_OK) {
        (void)Scm_NvDeserialize(Scm_NvWorkImage);
    }
    Scm_MemZero(Scm_NvWorkImage, (uint32)SCM_NV_IMAGE_SIZE);

    /* 建立 HAL 计数基线：统计从初始化时刻之后开始累计。 */
    Scm_LastTotalTicks = Scm_Hal_GetTotalTicks();
    Scm_LastIdleTicks = Scm_Hal_GetIdleTicks();
    Scm_LastContextSwitches = Scm_Hal_GetContextSwitchCount();
    Scm_LastPreemptions = Scm_Hal_GetPreemptionCount();
    Scm_LastPriorityInversions = Scm_Hal_GetPriorityInversionCount();
    for (i = 0U; i < SCM_MAX_IRQ; ++i) {
        Scm_LastIsrHalCounts[i] = Scm_Hal_GetIsrCount(i);
    }

    Scm_Initialized = TRUE;
}

boolean Scm_IsInitialized(void)
{
    return Scm_Initialized;
}

void Scm_DeInit(void)
{
    if (Scm_Initialized == TRUE) {
        (void)Scm_FlushPersistence();
    }
    Scm_ResetRuntime();
    Scm_Initialized = FALSE;
}

void Scm_MainFunction(void)
{
    uint32 totalTicks;
    uint32 idleTicks;
    uint32 totalDelta = 0U;
    uint32 idleDelta = 0U;
    uint32 busyDelta;
    uint32 loadPermill = 0U;
    uint32 count;
    uint32 delta;
    uint32 readyQueueMax;
    uint32 preemptions;
    uint32 priorityInversions;
    uint32 maxLatency;
    uint32 usage;
    uint32 size;
    uint8 percent;
    uint8 i;
    uint8 slot;

    if (Scm_Initialized == FALSE) {
        return;
    }

    /* CPU 负载：优先使用内核 tick 钩子累计，否则读取 HAL 绝对计数。 */
    if (Scm_HookTicksActive == TRUE) {
        totalDelta = Scm_HookTotalTicks - Scm_LastHookTotalTicks;
        idleDelta = Scm_HookIdleTicks - Scm_LastHookIdleTicks;
        Scm_LastHookTotalTicks = Scm_HookTotalTicks;
        Scm_LastHookIdleTicks = Scm_HookIdleTicks;
        if (idleDelta > totalDelta) {
            idleDelta = totalDelta;
        }
    } else {
        totalTicks = Scm_Hal_GetTotalTicks();
        idleTicks = Scm_Hal_GetIdleTicks();
        totalDelta = totalTicks - Scm_LastTotalTicks;
        idleDelta = idleTicks - Scm_LastIdleTicks;
        Scm_LastTotalTicks = totalTicks;
        Scm_LastIdleTicks = idleTicks;
        if (idleDelta > totalDelta) {
            idleDelta = totalDelta;
        }
    }
    if (totalDelta > 0U) {
        busyDelta = totalDelta - idleDelta;
        loadPermill = (uint32)(((uint64)busyDelta * (uint64)1000U) /
                               (uint64)totalDelta);
        if (loadPermill > 1000U) {
            loadPermill = 1000U;
        }
        Scm_Statistics.CpuLoadPermill = loadPermill;
        if (loadPermill > Scm_Statistics.CpuLoadPeakPermill) {
            Scm_Statistics.CpuLoadPeakPermill = loadPermill;
            Scm_NvDirty = TRUE;
        }
    }

    /* 性能采样：以周期 tick 增量近似一个调度周期的 CPU 周期数。 */
    slot = Scm_PerfIndex;
    Scm_PerfSamples[slot] = totalDelta;
    Scm_PerfIndex = (uint8)((slot + 1U) % SCM_PERF_SAMPLE_COUNT);
    if (Scm_PerfCount < SCM_PERF_SAMPLE_COUNT) {
        ++Scm_PerfCount;
    }

    /* 调度统计：增量累加，兼容 HAL 计数 32 位回绕。 */
    count = Scm_Hal_GetContextSwitchCount();
    Scm_Statistics.ContextSwitches += (uint32)(count - Scm_LastContextSwitches);
    Scm_LastContextSwitches = count;

    readyQueueMax = Scm_Hal_GetReadyQueueMax();
    if (readyQueueMax > Scm_Statistics.ReadyQueueMax) {
        Scm_Statistics.ReadyQueueMax = readyQueueMax;
    }
    preemptions = Scm_Hal_GetPreemptionCount();
    Scm_Statistics.Preemptions += (uint32)(preemptions - Scm_LastPreemptions);
    Scm_LastPreemptions = preemptions;
    priorityInversions = Scm_Hal_GetPriorityInversionCount();
    Scm_Statistics.PriorityInversions +=
        (uint32)(priorityInversions - Scm_LastPriorityInversions);
    Scm_LastPriorityInversions = priorityInversions;
    maxLatency = Scm_Hal_GetMaxScheduleLatencyUs();
    if (maxLatency > Scm_Statistics.MaxScheduleLatencyUs) {
        Scm_Statistics.MaxScheduleLatencyUs = maxLatency;
    }

    /* ISR HAL 计数增量（钩子计数由 ISR hook 直接更新）。 */
    for (i = 0U; i < SCM_MAX_IRQ; ++i) {
        count = Scm_Hal_GetIsrCount(i);
        delta = (uint32)(count - Scm_LastIsrHalCounts[i]);
        Scm_LastIsrHalCounts[i] = count;
        if (delta > 0U) {
            Scm_Isrs[i].TriggerCount += delta;
            Scm_Statistics.IsrTotalCnt += delta;
            Scm_SyncIsrMetrics(i);
        }
    }

    /* 任务栈监控：峰值、使用率与阈值告警。 */
    for (i = 0U; i < SCM_MAX_TASK; ++i) {
        usage = Scm_Hal_GetTaskStackUsage(i);
        size = Scm_Hal_GetTaskStackSize(i);
        Scm_Statistics.TaskStackUsageBytes[i] = usage;
        percent = Scm_UsagePercent(usage, size);
        if (percent > Scm_Statistics.TaskStackPeakPercent[i]) {
            Scm_Statistics.TaskStackPeakPercent[i] = percent;
            Scm_NvDirty = TRUE;
        }
        if (percent > Scm_Config.StackUsageThrPercent) {
            if (Scm_TaskStackAlarm[i] == FALSE) {
                Scm_TaskStackAlarm[i] = TRUE;
                ++Scm_Statistics.StackOverflowFaults;
                Scm_NvDirty = TRUE;
                Scm_LogEvent(SCM_EVENT_STACK_HIGH,
                             ((uint32)i << 16U) | (uint32)percent);
                Scm_DemReport(SCM_DEM_EVENT_STACK_OVERFLOW, TRUE);
            }
        } else if (Scm_TaskStackAlarm[i] == TRUE) {
            Scm_TaskStackAlarm[i] = FALSE;
            Scm_DemReport(SCM_DEM_EVENT_STACK_OVERFLOW, FALSE);
        }
    }

    /* ISR 栈监控。 */
    usage = Scm_Hal_GetIsrStackUsageBytes();
    size = Scm_Hal_GetIsrStackSize();
    percent = Scm_UsagePercent(usage, size);
    if (percent > Scm_Statistics.IsrStackPeakPercent) {
        Scm_Statistics.IsrStackPeakPercent = percent;
        Scm_NvDirty = TRUE;
    }
    if (percent > Scm_Config.StackUsageThrPercent) {
        if (Scm_IsrStackAlarm == FALSE) {
            Scm_IsrStackAlarm = TRUE;
            ++Scm_Statistics.StackOverflowFaults;
            Scm_NvDirty = TRUE;
            Scm_LogEvent(SCM_EVENT_STACK_HIGH,
                         ((uint32)0xFFU << 16U) | (uint32)percent);
            Scm_DemReport(SCM_DEM_EVENT_STACK_OVERFLOW, TRUE);
        }
    } else if (Scm_IsrStackAlarm == TRUE) {
        Scm_IsrStackAlarm = FALSE;
        Scm_DemReport(SCM_DEM_EVENT_STACK_OVERFLOW, FALSE);
    }

    /* CPU 过载上报：首次越限立即上报，持续越限按周期去抖。 */
    if (Scm_Statistics.CpuLoadPermill >
        (uint32)Scm_Config.CpuLoadThrPermill) {
        if (Scm_OverloadReported == FALSE) {
            Scm_OverloadReported = TRUE;
            Scm_OverloadHold = 0U;
            ++Scm_Statistics.CpuOverloadFaults;
            Scm_NvDirty = TRUE;
            Scm_LogEvent(SCM_EVENT_CPU_OVERLOAD,
                         Scm_Statistics.CpuLoadPermill / 10U);
            Scm_DemReport(SCM_DEM_EVENT_CPU_OVERLOAD, TRUE);
        } else if (Scm_OverloadHold < SCM_OVERLOAD_REPORT_INTERVAL) {
            ++Scm_OverloadHold;
        } else {
            Scm_OverloadHold = 0U;
            Scm_LogEvent(SCM_EVENT_CPU_OVERLOAD,
                         Scm_Statistics.CpuLoadPermill / 10U);
        }
    } else {
        if (Scm_OverloadReported == TRUE) {
            Scm_DemReport(SCM_DEM_EVENT_CPU_OVERLOAD, FALSE);
        }
        Scm_OverloadReported = FALSE;
        Scm_OverloadHold = 0U;
    }

    /* 周期 DLT 指标日志。 */
    if (Scm_Config.PeriodicLogCycles != 0U) {
        ++Scm_LogTimer;
        if (Scm_LogTimer >= Scm_Config.PeriodicLogCycles) {
            Scm_LogTimer = 0U;
            if (Dlt_IsInitialized() == TRUE) {
                if (Dlt_SendLogLevel(SCM_EVENT_PERIODIC_LOG,
                                     DLT_SEVERITY_INFO,
                                     Scm_Statistics.CpuLoadPermill) == E_OK) {
                    ++Scm_Statistics.DltReports;
                }
            }
        }
    } else {
        Scm_LogTimer = 0U;
    }

    Scm_RefreshMetrics();
    if (Scm_NvDirty == TRUE) {
        (void)Scm_FlushPersistence();
    }
}

/*==============================================================================
 * 钩子接口
 *============================================================================*/

void Scm_IdleHook(uint32 idleTicks)
{
    if (Scm_Initialized == FALSE) {
        return;
    }
    Scm_HookIdleTicks += idleTicks;
    Scm_HookTicksActive = TRUE;
}

void Scm_TotalTicksHook(uint32 totalTicks)
{
    if (Scm_Initialized == FALSE) {
        return;
    }
    Scm_HookTotalTicks += totalTicks;
    Scm_HookTicksActive = TRUE;
}

void Scm_TaskSwitchInHook(uint8 taskId)
{
    Scm_TaskStatType *task;

    if ((Scm_Initialized == FALSE) || (taskId >= SCM_MAX_TASK)) {
        return;
    }
    task = &Scm_Tasks[taskId];
    task->LastStartTimeUs = Scm_Hal_GetTimeUs();
    task->InExecution = TRUE;
    if (task->ActivateCnt < 0xFFFFFFFFUL) {
        ++task->ActivateCnt;
    }
    Scm_SyncTaskMetrics(taskId);
}

void Scm_TaskSwitchOutHook(uint8 taskId)
{
    Scm_TaskStatType *task;
    uint32 elapsed;

    if ((Scm_Initialized == FALSE) || (taskId >= SCM_MAX_TASK)) {
        return;
    }
    task = &Scm_Tasks[taskId];
    if (task->InExecution == FALSE) {
        return;
    }
    elapsed = (uint32)(Scm_Hal_GetTimeUs() - task->LastStartTimeUs);
    task->InExecution = FALSE;
    if ((0xFFFFFFFFUL - task->TotalExecTimeUs) < elapsed) {
        task->TotalExecTimeUs = 0xFFFFFFFFUL;
    } else {
        task->TotalExecTimeUs += elapsed;
    }
    if (elapsed > task->MaxExecTimeUs) {
        task->MaxExecTimeUs = elapsed;
        Scm_NvDirty = TRUE;
    }
    if ((Scm_Config.TaskMaxTimeThrUs != 0U) &&
        (elapsed > Scm_Config.TaskMaxTimeThrUs)) {
        if (Scm_TaskOvertimeAlarm[taskId] == FALSE) {
            Scm_TaskOvertimeAlarm[taskId] = TRUE;
            ++Scm_Statistics.TaskOvertimeFaults;
            Scm_NvDirty = TRUE;
            Scm_LogEvent(SCM_EVENT_TASK_OVERTIME,
                         ((uint32)taskId << 16U) | (elapsed & 0xFFFFUL));
            Scm_DemReport(SCM_DEM_EVENT_TASK_OVERTIME, TRUE);
        }
    } else if (Scm_TaskOvertimeAlarm[taskId] == TRUE) {
        Scm_TaskOvertimeAlarm[taskId] = FALSE;
        Scm_DemReport(SCM_DEM_EVENT_TASK_OVERTIME, FALSE);
    }
    Scm_SyncTaskMetrics(taskId);
}

void Scm_TaskBlockedHook(uint8 taskId, uint32 blockedUs)
{
    Scm_TaskStatType *task;

    if ((Scm_Initialized == FALSE) || (taskId >= SCM_MAX_TASK)) {
        return;
    }
    task = &Scm_Tasks[taskId];
    if ((0xFFFFFFFFUL - task->BlockedTimeUs) < blockedUs) {
        task->BlockedTimeUs = 0xFFFFFFFFUL;
    } else {
        task->BlockedTimeUs += blockedUs;
    }
    Scm_SyncTaskMetrics(taskId);
}

void Scm_IsrEnterHook(uint8 irqId)
{
    Scm_IsrStatType *isr;
    Scm_IsrStackEntryType *entry;
    uint32 now;

    if ((Scm_Initialized == FALSE) || (irqId >= SCM_MAX_IRQ)) {
        return;
    }
    now = Scm_Hal_GetTimeUs();
    isr = &Scm_Isrs[irqId];
    if (isr->TriggerCount < 0xFFFFFFFFUL) {
        ++isr->TriggerCount;
    }
    if (Scm_Statistics.IsrTotalCnt < 0xFFFFFFFFUL) {
        ++Scm_Statistics.IsrTotalCnt;
    }
    isr->LastEnterTimeUs = now;
    isr->Active = TRUE;
    Scm_SyncIsrMetrics(irqId);

    if (Scm_IsrStackDepth < SCM_MAX_ISR_NESTING) {
        entry = &Scm_IsrStack[Scm_IsrStackDepth];
        entry->irqId = irqId;
        entry->startTimeUs = now;
        entry->used = TRUE;
        ++Scm_IsrStackDepth;
        if (Scm_IsrStackDepth > isr->MaxNestingDepth) {
            isr->MaxNestingDepth = Scm_IsrStackDepth;
        }
        if (Scm_IsrStackDepth > Scm_Statistics.IsrMaxNestingDepth) {
            Scm_Statistics.IsrMaxNestingDepth = Scm_IsrStackDepth;
        }
    }
}

void Scm_IsrExitHook(uint8 irqId)
{
    Scm_IsrStatType *isr;
    Scm_IsrStackEntryType *entry;
    uint32 now;
    uint32 elapsed;
    uint8 i;
    boolean activeSameIrq = FALSE;

    if ((Scm_Initialized == FALSE) || (irqId >= SCM_MAX_IRQ)) {
        return;
    }
    if (Scm_IsrStackDepth == 0U) {
        Scm_Isrs[irqId].Active = FALSE;
        return;
    }
    entry = &Scm_IsrStack[Scm_IsrStackDepth - 1U];
    if (entry->irqId != irqId) {
        return;
    }
    now = Scm_Hal_GetTimeUs();
    elapsed = (uint32)(now - entry->startTimeUs);
    --Scm_IsrStackDepth;
    entry->used = FALSE;

    isr = &Scm_Isrs[irqId];
    for (i = 0U; i < Scm_IsrStackDepth; ++i) {
        if ((Scm_IsrStack[i].used == TRUE) &&
            (Scm_IsrStack[i].irqId == irqId)) {
            activeSameIrq = TRUE;
        }
    }
    isr->Active = activeSameIrq;
    if (elapsed > isr->MaxExecTimeUs) {
        isr->MaxExecTimeUs = elapsed;
    }
    if (elapsed > Scm_Statistics.IsrMaxTimeUs) {
        Scm_Statistics.IsrMaxTimeUs = elapsed;
        Scm_NvDirty = TRUE;
    }
    if ((Scm_Config.IsrMaxTimeThrUs != 0U) &&
        (elapsed > Scm_Config.IsrMaxTimeThrUs)) {
        if (Scm_IsrOvertimeAlarm[irqId] == FALSE) {
            Scm_IsrOvertimeAlarm[irqId] = TRUE;
            ++Scm_Statistics.IsrOvertimeFaults;
            Scm_NvDirty = TRUE;
            Scm_LogEvent(SCM_EVENT_ISR_OVERTIME,
                         ((uint32)irqId << 16U) | (elapsed & 0xFFFFUL));
            Scm_DemReport(SCM_DEM_EVENT_ISR_OVERTIME, TRUE);
        }
    } else if (Scm_IsrOvertimeAlarm[irqId] == TRUE) {
        Scm_IsrOvertimeAlarm[irqId] = FALSE;
        Scm_DemReport(SCM_DEM_EVENT_ISR_OVERTIME, FALSE);
    }
    Scm_SyncIsrMetrics(irqId);
}

/*==============================================================================
 * 查询接口
 *============================================================================*/

Std_ReturnType Scm_GetCpuLoad(uint8 *percent)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (percent == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *percent = (uint8)(Scm_Statistics.CpuLoadPermill / 10U);
    if (*percent > (uint8)100U) {
        *percent = (uint8)100U;
    }
    return E_OK;
}

uint16 Scm_GetCpuLoadPermill(void)
{
    if (Scm_Initialized == FALSE) {
        return 0U;
    }
    return (uint16)Scm_Statistics.CpuLoadPermill;
}

uint32 Scm_GetCpuLoadPeakPermill(void)
{
    if (Scm_Initialized == FALSE) {
        return 0U;
    }
    return Scm_Statistics.CpuLoadPeakPermill;
}

Std_ReturnType Scm_GetTaskStackUsage(uint8 taskId, uint32 *bytes)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (bytes == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (taskId >= SCM_MAX_TASK) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    *bytes = Scm_Hal_GetTaskStackUsage(taskId);
    return E_OK;
}

Std_ReturnType Scm_GetIsrCount(uint8 irqId, uint32 *count)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (count == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (irqId >= SCM_MAX_IRQ) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    *count = Scm_Isrs[irqId].TriggerCount;
    return E_OK;
}

Std_ReturnType Scm_GetSchedulingStats(uint32 *contextSwitches,
                                      uint32 *readyQueueMax)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((contextSwitches == NULL_PTR) || (readyQueueMax == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *contextSwitches = Scm_Statistics.ContextSwitches;
    *readyQueueMax = Scm_Statistics.ReadyQueueMax;
    return E_OK;
}

Std_ReturnType Scm_GetSchedulingStatsEx(Scm_SchedulingStatsType *pStats)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (pStats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    pStats->ContextSwitches = Scm_Statistics.ContextSwitches;
    pStats->ReadyQueueMax = Scm_Statistics.ReadyQueueMax;
    pStats->Preemptions = Scm_Statistics.Preemptions;
    pStats->MaxScheduleLatencyUs = Scm_Statistics.MaxScheduleLatencyUs;
    pStats->PriorityInversions = Scm_Statistics.PriorityInversions;
    return E_OK;
}

Std_ReturnType Scm_GetTaskStatistics(uint8 taskId, Scm_TaskStatType *pStat)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (pStat == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (taskId >= SCM_MAX_TASK) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    *pStat = Scm_Tasks[taskId];
    return E_OK;
}

Std_ReturnType Scm_GetIsrStatistics(uint8 irqId, Scm_IsrStatType *pStat)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (pStat == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (irqId >= SCM_MAX_IRQ) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    *pStat = Scm_Isrs[irqId];
    return E_OK;
}

uint32 Scm_GetTaskMaxExecTime(uint8 taskId)
{
    if ((Scm_Initialized == FALSE) || (taskId >= SCM_MAX_TASK)) {
        return 0U;
    }
    return Scm_Tasks[taskId].MaxExecTimeUs;
}

uint8 Scm_GetStackPeakPercent(uint8 taskId)
{
    if ((Scm_Initialized == FALSE) || (taskId >= SCM_MAX_TASK)) {
        return 0U;
    }
    return Scm_Statistics.TaskStackPeakPercent[taskId];
}

uint8 Scm_GetIsrStackPeakPercent(void)
{
    if (Scm_Initialized == FALSE) {
        return 0U;
    }
    return Scm_Statistics.IsrStackPeakPercent;
}

uint32 Scm_GetIsrMaxTimeUs(void)
{
    if (Scm_Initialized == FALSE) {
        return 0U;
    }
    return Scm_Statistics.IsrMaxTimeUs;
}

Std_ReturnType Scm_GetStatistics(Scm_StatisticsType *pStatistics)
{
    if (pStatistics == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Scm_RefreshMetrics();
    *pStatistics = Scm_Statistics;
    return E_OK;
}

Std_ReturnType Scm_ReadDfxCounter(uint16 counterId, uint32 *value)
{
    if (value == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    return Dfs_ReadDfxCounter(counterId, value);
}

Std_ReturnType Scm_GetPerfSample(uint8 index, uint32 *cycles)
{
    uint8 slot;

    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (cycles == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (index >= SCM_PERF_SAMPLE_COUNT) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (index >= Scm_PerfCount) {
        return E_NOT_OK;    /* 采样尚未填满该槽位 */
    }

    slot = (uint8)((Scm_PerfIndex + (uint8)(SCM_PERF_SAMPLE_COUNT - 1U) -
                    index) % SCM_PERF_SAMPLE_COUNT);
    *cycles = Scm_PerfSamples[slot];
    return E_OK;
}

/*==============================================================================
 * 配置与持久化
 *============================================================================*/

Std_ReturnType Scm_SetCpuLoadThreshold(uint8 percent)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (percent > (uint8)100U) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    Scm_Config.CpuLoadThrPermill = (uint16)((uint16)percent * 10U);
    return E_OK;
}

Std_ReturnType Scm_SetConfig(const Scm_ConfigType *pConfig)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((pConfig->CpuLoadThrPermill > (uint16)1000U) ||
        (pConfig->StackUsageThrPercent > (uint8)100U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    Scm_Config = *pConfig;
    return E_OK;
}

Std_ReturnType Scm_GetConfig(Scm_ConfigType *pConfig)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *pConfig = Scm_Config;
    return E_OK;
}

Std_ReturnType Scm_FlushPersistence(void)
{
    uint16 i;

    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Scm_RefreshMetrics();
    Scm_NvSerialize(Scm_NvWorkImage);
    if (Scm_Hal_NvWrite(Scm_NvWorkImage, SCM_NV_IMAGE_SIZE) != E_OK) {
        Scm_MemZero(Scm_NvWorkImage, (uint32)SCM_NV_IMAGE_SIZE);
        return E_NOT_OK;
    }
    for (i = 0U; i < SCM_NV_IMAGE_SIZE; ++i) {
        Scm_NvWorkImage[i] = 0U;
    }
    Scm_NvDirty = FALSE;
    return E_OK;
}

Std_ReturnType Scm_FormatStorage(void)
{
    Scm_MemZero(Scm_NvDefaultImage, (uint32)SCM_NV_IMAGE_SIZE);
    Scm_MemZero(Scm_NvWorkImage, (uint32)SCM_NV_IMAGE_SIZE);
    Scm_NvDirty = FALSE;
    return E_OK;
}

Std_ReturnType Scm_ReportProtectionError(uint32 errorCode, uint32 errorParam)
{
    uint16 demEvent;

    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Scm_DfxStatus.ProtectionErrorCount < 0xFFFFFFFFUL) {
        ++Scm_DfxStatus.ProtectionErrorCount;
    }
    Scm_DfxStatus.LastErrorCode = errorCode;
    Scm_DfxStatus.LastErrorParam = errorParam;
    Scm_DfxStatus.LastErrorTimestamp = Scm_Hal_GetTimeUs();

    demEvent = (errorCode == 13UL) ? SCM_DEM_EVENT_STACK_OVERFLOW
                                   : SCM_DEM_EVENT_PROTECTION;
    if (Dem_IsInitialized() == TRUE) {
        (void)Dem_ReportErrorStatus(demEvent, DEM_EVENT_STATUS_FAILED);
    }
    if (Dlt_IsInitialized() == TRUE) {
        if (Dlt_Log(DLT_SEVERITY_ERROR, BSW_MODULE_ID_SCM,
                    "OS protection error code=%u param=%u",
                    (unsigned int)errorCode,
                    (unsigned int)errorParam) == E_OK) {
            ++Scm_DfxStatus.DfxReports;
            ++Scm_Statistics.DltReports;
        }
    }
    return E_OK;
}

Std_ReturnType Scm_ReportDfxEvent(uint16 eventId, uint32 value)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Scm_DfxStatus.DfxEventCount < 0xFFFFFFFFUL) {
        ++Scm_DfxStatus.DfxEventCount;
    }
    if (Dlt_IsInitialized() == TRUE) {
        if (Dlt_SendLog(eventId, value) == E_OK) {
            ++Scm_DfxStatus.DfxReports;
            ++Scm_Statistics.DltReports;
        }
    }
    return E_OK;
}

Std_ReturnType Scm_StoreDfxSnapshot(const uint8 *pData, uint16 Length,
                                    uint32 Checksum)
{
    uint16 i;

    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (pData == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Length == 0U) || (Length > SCM_DFX_SNAPSHOT_MAX_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    for (i = 0U; i < Length; ++i) {
        Scm_DfxSnapshot[i] = pData[i];
    }
    Scm_DfxStatus.LastSnapshotLength = (uint32)Length;
    Scm_DfxStatus.LastSnapshotChecksum = Checksum;
    return E_OK;
}

Std_ReturnType Scm_GetDfxStatus(Scm_DfxStatusType *pStatus)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (pStatus == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *pStatus = Scm_DfxStatus;
    return E_OK;
}

const Scm_DfxStatusType *Scm_GetDfxXcpMetrics(uint32 *pLength)
{
    if (pLength == NULL_PTR) {
        return NULL_PTR;
    }
    *pLength = 0U;
    if (Scm_Initialized == FALSE) {
        return NULL_PTR;
    }
    *pLength = (uint32)sizeof(Scm_DfxStatusType);
    return &Scm_DfxStatus;
}

Std_ReturnType Scm_BindDfxXcp(void)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    return Xcp_RegisterMemoryRegion(SCM_DFX_XCP_BASE_ADDRESS,
                                    (uint32)sizeof(Scm_DfxStatusType),
                                    (uint8 *)&Scm_DfxStatus, FALSE, 0U);
}

const Scm_StatisticsType *Scm_GetXcpMetrics(uint32 *pLength)
{
    if (pLength == NULL_PTR) {
        return NULL_PTR;
    }
    *pLength = 0U;
    if (Scm_Initialized == FALSE) {
        return NULL_PTR;
    }
    Scm_RefreshMetrics();
    *pLength = (uint32)sizeof(Scm_StatisticsType);
    return &Scm_Statistics;
}

Std_ReturnType Scm_BindXcp(void)
{
    if (Scm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    return Xcp_RegisterMemoryRegion(SCM_XCP_BASE_ADDRESS,
                                    (uint32)sizeof(Scm_StatisticsType),
                                    (uint8 *)&Scm_Statistics, FALSE, 0U);
}

void Scm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SCM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_SCM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
