/**
 * @file    Scm.c
 * @brief   Scm 实现：CPU 负载、调度统计、ISR 计数、性能采样与过载上报。
 *
 * 负载计算：load = 100 - idle/total*100，使用一个主函数周期内的 tick 增量。
 * 全部统计为静态分配；OS 数据经弱 HAL 钩子进入，主机侧默认给出确定性模拟值。
 */

#include "Scm.h"
#include "Det.h"
#include "Dfs.h"

/* 诊断日志通道由 Dlt 提供；此处局部声明，避免与诊断栈头文件耦合。 */
extern void Dlt_SendLog(uint16 eventId, uint32 data);

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static boolean Scm_Initialized;
static boolean Scm_OverloadReported;
static uint8   Scm_LoadThreshold;
static uint8   Scm_OverloadHold;
static uint8   Scm_PerfIndex;
static uint8   Scm_PerfCount;
static uint32  Scm_CpuLoad;
static uint32  Scm_LastIdleTicks;
static uint32  Scm_LastTotalTicks;
static uint32  Scm_ContextSwitches;
static uint32  Scm_LastContextSwitches;
static uint32  Scm_ReadyQueueMax;
static uint32  Scm_IsrCounts[SCM_MAX_IRQ];
static uint32  Scm_LastIsrCounts[SCM_MAX_IRQ];
static uint32  Scm_PerfSamples[SCM_PERF_SAMPLE_COUNT];
static uint32  Scm_HalHostStep;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define SCM_WEAK    __attribute__((weak))
#else
#define SCM_WEAK
#endif

SCM_WEAK uint32 Scm_Hal_GetTotalTicks(void)
{
    /* 主机模拟：每个主函数周期推进 1000 tick。 */
    ++Scm_HalHostStep;
    return Scm_HalHostStep * (uint32)1000U;
}

SCM_WEAK uint32 Scm_Hal_GetIdleTicks(void)
{
    /* 主机模拟：约 70% 时间空闲，负载稳定在 30% 左右。 */
    return Scm_HalHostStep * (uint32)700U;
}

SCM_WEAK uint32 Scm_Hal_GetIsrCount(uint8 irqId)
{
    /* 主机模拟：每 8 个周期产生一次中断计数。 */
    return (Scm_HalHostStep / (uint32)8U) + (uint32)irqId;
}

SCM_WEAK uint32 Scm_Hal_GetTaskStackUsage(uint8 taskId)
{
    /* 主机模拟：任务号越大栈占用越高。 */
    return (uint32)64U + ((uint32)taskId * (uint32)32U);
}

SCM_WEAK uint32 Scm_Hal_GetContextSwitchCount(void)
{
    /* 主机模拟：每个周期至少一次调度。 */
    return Scm_HalHostStep / (uint32)5U;
}

SCM_WEAK uint32 Scm_Hal_GetReadyQueueMax(void)
{
    /* 主机模拟：就绪队列峰值在 0..4 之间变化。 */
    return Scm_HalHostStep % (uint32)5U;
}

/**
 * @brief  清零统计量（不含 HAL 基线）。
 */
static void Scm_ResetStatistics(void)
{
    uint8 i;

    Scm_CpuLoad = 0U;
    Scm_ContextSwitches = 0U;
    Scm_ReadyQueueMax = 0U;
    Scm_OverloadReported = FALSE;
    Scm_OverloadHold = 0U;
    Scm_PerfIndex = 0U;
    Scm_PerfCount = 0U;

    for (i = 0U; i < SCM_MAX_IRQ; ++i) {
        Scm_IsrCounts[i] = 0U;
        Scm_LastIsrCounts[i] = 0U;
    }
    for (i = 0U; i < SCM_PERF_SAMPLE_COUNT; ++i) {
        Scm_PerfSamples[i] = 0U;
    }
}

void Scm_Init(void)
{
    uint8 i;

    Scm_Initialized = FALSE;
    Scm_LoadThreshold = SCM_DEFAULT_CPU_LOAD_THRESHOLD;
    Scm_ResetStatistics();

    /* 建立基线：统计从初始化时刻之后开始累计。 */
    Scm_LastTotalTicks = Scm_Hal_GetTotalTicks();
    Scm_LastIdleTicks = Scm_Hal_GetIdleTicks();
    Scm_LastContextSwitches = Scm_Hal_GetContextSwitchCount();
    for (i = 0U; i < SCM_MAX_IRQ; ++i) {
        Scm_LastIsrCounts[i] = Scm_Hal_GetIsrCount(i);
    }

    Scm_Initialized = TRUE;
}

void Scm_DeInit(void)
{
    Scm_ResetStatistics();
    Scm_Initialized = FALSE;
}

void Scm_MainFunction(void)
{
    uint32 totalTicks;
    uint32 idleTicks;
    uint32 deltaTotal;
    uint32 deltaIdle;
    uint32 load;
    uint32 contextSwitches;
    uint32 readyQueueMax;
    uint32 count;
    uint8 i;
    uint8 slot;

    if (Scm_Initialized == FALSE) {
        return;
    }

    totalTicks = Scm_Hal_GetTotalTicks();
    idleTicks = Scm_Hal_GetIdleTicks();

    deltaTotal = totalTicks - Scm_LastTotalTicks;
    deltaIdle = idleTicks - Scm_LastIdleTicks;
    Scm_LastTotalTicks = totalTicks;
    Scm_LastIdleTicks = idleTicks;

    if (deltaTotal > 0U) {
        if (deltaIdle >= deltaTotal) {
            load = 0U;
        } else {
            load = (uint32)100U -
                   (uint32)(((uint64)deltaIdle * (uint64)100U) /
                            (uint64)deltaTotal);
        }
        if (load > (uint32)100U) {
            load = (uint32)100U;
        }
        Scm_CpuLoad = load;
    }

    /* 性能采样：以 tick 增量近似一个调度周期的 CPU 周期数。 */
    slot = Scm_PerfIndex;
    Scm_PerfSamples[slot] = deltaTotal;
    Scm_PerfIndex = (uint8)((slot + 1U) % SCM_PERF_SAMPLE_COUNT);
    if (Scm_PerfCount < SCM_PERF_SAMPLE_COUNT) {
        ++Scm_PerfCount;
    }

    /* 调度统计：增量累加，兼容 HAL 计数 32 位回绕。 */
    contextSwitches = Scm_Hal_GetContextSwitchCount();
    Scm_ContextSwitches += (uint32)(contextSwitches - Scm_LastContextSwitches);
    Scm_LastContextSwitches = contextSwitches;

    readyQueueMax = Scm_Hal_GetReadyQueueMax();
    if (readyQueueMax > Scm_ReadyQueueMax) {
        Scm_ReadyQueueMax = readyQueueMax;
    }

    /* ISR 计数：对 HAL 绝对计数做增量累加。 */
    for (i = 0U; i < SCM_MAX_IRQ; ++i) {
        count = Scm_Hal_GetIsrCount(i);
        Scm_IsrCounts[i] += (uint32)(count - Scm_LastIsrCounts[i]);
        Scm_LastIsrCounts[i] = count;
    }

    /* 过载上报：首次越限立即上报，持续越限按周期去抖。 */
    if (Scm_CpuLoad > (uint32)Scm_LoadThreshold) {
        if (Scm_OverloadReported == FALSE) {
            Dlt_SendLog(SCM_EVENT_CPU_OVERLOAD, Scm_CpuLoad);
            Scm_OverloadReported = TRUE;
            Scm_OverloadHold = 0U;
        } else if (Scm_OverloadHold < SCM_OVERLOAD_REPORT_INTERVAL) {
            ++Scm_OverloadHold;
        } else {
            Dlt_SendLog(SCM_EVENT_CPU_OVERLOAD, Scm_CpuLoad);
            Scm_OverloadHold = 0U;
        }
    } else {
        Scm_OverloadReported = FALSE;
        Scm_OverloadHold = 0U;
    }
}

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
    *percent = (uint8)Scm_CpuLoad;
    return E_OK;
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
    *count = Scm_IsrCounts[irqId];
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
    *contextSwitches = Scm_ContextSwitches;
    *readyQueueMax = Scm_ReadyQueueMax;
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
    Scm_LoadThreshold = percent;
    return E_OK;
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
