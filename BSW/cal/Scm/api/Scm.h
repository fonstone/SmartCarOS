/**
 * @file    Scm.h
 * @brief   SmartCarOs 运行监控（SmartCar Monitor）。
 *
 * Scm 采集 CPU 负载、任务执行/激活/阻塞、ISR 次数与执行时间、任务/ISR 栈峰值、
 * 调度切换/抢占/就绪队列峰值/最大调度时延/优先级反转，支持阈值告警联动
 * Dlt/Dem、NvM 峰值与故障计数持久化、XCP 只读指标区映射以及 Dfs DFX 计数转发。
 * OS 相关数据由目标板通过弱 HAL 与钩子接口提供，主机侧内置确定性模拟值。
 */

#ifndef SCM_H
#define SCM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/*==============================================================================
 * 规模配置
 *============================================================================*/
/** @brief 性能采样环形缓冲深度。 */
#define SCM_PERF_SAMPLE_COUNT           ((uint8)16U)
/** @brief 受监控任务数量上限。 */
#define SCM_MAX_TASK                    ((uint8)8U)
/** @brief 受监控 ISR 数量上限。 */
#define SCM_MAX_IRQ                     ((uint8)16U)
/** @brief ISR 嵌套栈深度上限。 */
#define SCM_MAX_ISR_NESTING             ((uint8)8U)
/** @brief CPU 负载默认阈值（百分比）。 */
#define SCM_DEFAULT_CPU_LOAD_THRESHOLD  ((uint8)80U)
/** @brief 默认 CPU 负载告警阈值（千分比）。 */
#define SCM_DEFAULT_CPU_LOAD_THR_PERMILL ((uint16)800U)
/** @brief 默认栈使用率告警阈值（百分比）。 */
#define SCM_DEFAULT_STACK_THR_PERCENT   ((uint8)80U)
/** @brief 默认 ISR 最大执行时间阈值（微秒）。 */
#define SCM_DEFAULT_ISR_MAX_TIME_US     ((uint32)1000UL)
/** @brief 默认任务最大执行时间阈值（微秒）。 */
#define SCM_DEFAULT_TASK_MAX_TIME_US    ((uint32)5000UL)
/** @brief 默认周期 DLT 日志间隔（主函数周期数）。 */
#define SCM_DEFAULT_PERIODIC_LOG_CYCLES ((uint16)100U)
/** @brief 持续过载时的重复上报间隔（主函数周期数）。 */
#define SCM_OVERLOAD_REPORT_INTERVAL    ((uint8)100U)
/** @brief NvM 持久化映像长度（字节）。 */
#define SCM_NV_IMAGE_SIZE               ((uint16)128U)
/** @brief 监控指标映射到 XCP 的只读基址。 */
#define SCM_XCP_BASE_ADDRESS            ((uint32)0x30000000UL)
/** @brief DFX 状态映射到 XCP 的只读基址。 */
#define SCM_DFX_XCP_BASE_ADDRESS        ((uint32)0x30001000UL)
/** @brief DFX 快照暂存最大字节数。 */
#define SCM_DFX_SNAPSHOT_MAX_SIZE       ((uint16)256U)

/** @brief DLT 事件 ID：CPU 过载。 */
#define SCM_EVENT_CPU_OVERLOAD          ((uint16)0x0501U)
/** @brief DLT 事件 ID：任务执行超时。 */
#define SCM_EVENT_TASK_OVERTIME         ((uint16)0x0502U)
/** @brief DLT 事件 ID：栈使用率超限。 */
#define SCM_EVENT_STACK_HIGH            ((uint16)0x0503U)
/** @brief DLT 事件 ID：ISR 执行超时。 */
#define SCM_EVENT_ISR_OVERTIME          ((uint16)0x0504U)
/** @brief DLT 事件 ID：周期指标日志。 */
#define SCM_EVENT_PERIODIC_LOG          ((uint16)0x0510U)
/** @brief DLT 事件 ID：OS 保护错误。 */
#define SCM_EVENT_PROTECTION_ERROR      ((uint16)0x0505U)
/** @brief DLT 事件 ID：DFX 快照。 */
#define SCM_EVENT_DFX_SNAPSHOT          ((uint16)0x0506U)

/** @brief Dem 事件 ID：CPU 过载。 */
#define SCM_DEM_EVENT_CPU_OVERLOAD      ((uint16)8U)
/** @brief Dem 事件 ID：栈溢出风险。 */
#define SCM_DEM_EVENT_STACK_OVERFLOW    ((uint16)9U)
/** @brief Dem 事件 ID：ISR 执行超时。 */
#define SCM_DEM_EVENT_ISR_OVERTIME      ((uint16)10U)
/** @brief Dem 事件 ID：任务执行超时。 */
#define SCM_DEM_EVENT_TASK_OVERTIME     ((uint16)11U)
/** @brief Dem 事件 ID：OS 保护错误。 */
#define SCM_DEM_EVENT_PROTECTION        ((uint16)12U)

/*==============================================================================
 * 配置与统计类型
 *============================================================================*/
/** @brief 监控阈值配置。 */
typedef struct Scm_ConfigType_tag {
    uint16 CpuLoadThrPermill;   /**< CPU 负载告警阈值（千分比 0..1000）。 */
    uint8  StackUsageThrPercent;/**< 栈使用率告警阈值（百分比 0..100）。 */
    uint32 IsrMaxTimeThrUs;     /**< ISR 最大执行时间阈值（微秒，0=关闭）。 */
    uint32 TaskMaxTimeThrUs;    /**< 任务最大执行时间阈值（微秒，0=关闭）。 */
    uint16 PeriodicLogCycles;   /**< 周期 DLT 日志间隔（0=关闭）。 */
} Scm_ConfigType;

/** @brief 单个任务运行统计。 */
typedef struct Scm_TaskStatType_tag {
    uint32  ActivateCnt;        /**< 切入/激活次数。 */
    uint32  TotalExecTimeUs;    /**< 累计执行时间（微秒）。 */
    uint32  MaxExecTimeUs;      /**< 最大执行时间（微秒）。 */
    uint32  BlockedTimeUs;      /**< 累计阻塞时间（微秒）。 */
    uint32  LastStartTimeUs;    /**< 最近切入时间（微秒）。 */
    boolean InExecution;        /**< 当前正在执行。 */
} Scm_TaskStatType;

/** @brief 单个 ISR 运行统计。 */
typedef struct Scm_IsrStatType_tag {
    uint32  TriggerCount;       /**< 累计触发次数。 */
    uint32  MaxExecTimeUs;      /**< 最大执行时间（微秒）。 */
    uint32  LastEnterTimeUs;    /**< 最近进入时间（微秒）。 */
    uint8   MaxNestingDepth;    /**< 最大嵌套深度。 */
    boolean Active;             /**< 当前在 ISR 中。 */
} Scm_IsrStatType;

/** @brief 调度与实时性统计扩展。 */
typedef struct Scm_SchedulingStatsType_tag {
    uint32 ContextSwitches;     /**< 累计上下文切换次数。 */
    uint32 ReadyQueueMax;       /**< 就绪队列峰值。 */
    uint32 Preemptions;         /**< 累计抢占次数。 */
    uint32 MaxScheduleLatencyUs;/**< 最大调度延迟（微秒）。 */
    uint32 PriorityInversions;  /**< 累计优先级反转次数。 */
} Scm_SchedulingStatsType;

/** @brief OS 扩展与 DFX 状态（同时作为 XCP 只读可观测映像）。 */
typedef struct Scm_DfxStatusType_tag {
    uint32 ProtectionErrorCount;
    uint32 DfxEventCount;
    uint32 LastErrorCode;
    uint32 LastErrorParam;
    uint32 LastErrorTask;
    uint32 LastErrorTimestamp;
    uint32 LastSnapshotChecksum;
    uint32 LastSnapshotLength;
    uint32 DfxReports;
} Scm_DfxStatusType;

/** @brief Scm 全量运行统计（同时作为 XCP 只读可观测映像）。 */
typedef struct Scm_StatisticsType_tag {
    uint32 CpuLoadPermill;          /**< 最近周期 CPU 负载（千分比）。 */
    uint32 CpuLoadPeakPermill;      /**< CPU 负载峰值（千分比）。 */
    uint32 ContextSwitches;         /**< 累计上下文切换次数。 */
    uint32 Preemptions;             /**< 累计抢占次数。 */
    uint32 ReadyQueueMax;           /**< 就绪队列峰值。 */
    uint32 MaxScheduleLatencyUs;    /**< 最大调度延迟（微秒）。 */
    uint32 PriorityInversions;      /**< 累计优先级反转次数。 */
    uint32 IsrTotalCnt;             /**< 累计中断触发总次数。 */
    uint32 IsrMaxTimeUs;            /**< 最大 ISR 执行时间（微秒）。 */
    uint8  IsrMaxNestingDepth;      /**< 最大 ISR 嵌套深度。 */
    uint8  IsrStackPeakPercent;     /**< ISR 栈使用率峰值（百分比）。 */
    uint8  Reserved0;               /**< 对齐保留。 */
    uint8  Reserved1;               /**< 对齐保留。 */
    uint32 CpuOverloadFaults;       /**< CPU 过载事件次数。 */
    uint32 StackOverflowFaults;     /**< 栈使用率超限事件次数。 */
    uint32 TaskOvertimeFaults;      /**< 任务执行超时事件次数。 */
    uint32 IsrOvertimeFaults;       /**< ISR 执行超时事件次数。 */
    uint32 DltReports;              /**< 已输出 DLT 日志条数。 */
    uint32 TaskActivateCnt[SCM_MAX_TASK];
    uint32 TaskTotalExecTimeUs[SCM_MAX_TASK];
    uint32 TaskMaxExecTimeUs[SCM_MAX_TASK];
    uint32 TaskBlockedTimeUs[SCM_MAX_TASK];
    uint32 TaskStackUsageBytes[SCM_MAX_TASK];
    uint8  TaskStackPeakPercent[SCM_MAX_TASK];
    uint32 IsrTriggerCnt[SCM_MAX_IRQ];
    uint32 IsrMaxExecTimeUs[SCM_MAX_IRQ];
} Scm_StatisticsType;

/*==============================================================================
 * 公开 API
 *============================================================================*/
/** @brief 初始化监控模块并建立 HAL 计数基线。 */
void Scm_Init(void);
/** @brief 查询监控模块是否已初始化。 */
boolean Scm_IsInitialized(void);
/** @brief 反初始化监控模块并清零全部统计。 */
void Scm_DeInit(void);
/** @brief 周期主函数：刷新 CPU 负载、调度统计、ISR 计数、栈监控与性能采样。 */
void Scm_MainFunction(void);

/**
 * @brief  读取最近一个周期计算的 CPU 负载。
 * @param  percent 输出百分比（0..100）。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_GetCpuLoad(uint8 *percent);

/**
 * @brief  读取 CPU 负载千分比（0..1000）。
 */
uint16 Scm_GetCpuLoadPermill(void);

/**
 * @brief  读取 CPU 负载峰值千分比（0..1000）。
 */
uint32 Scm_GetCpuLoadPeakPermill(void);

/**
 * @brief  读取指定任务的栈使用量。
 * @param  taskId 任务号。
 * @param  bytes  输出字节数。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_GetTaskStackUsage(uint8 taskId, uint32 *bytes);

/**
 * @brief  读取指定中断的累计触发次数。
 * @param  irqId 中断号。
 * @param  count 输出累计次数。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_GetIsrCount(uint8 irqId, uint32 *count);

/**
 * @brief  读取调度统计。
 * @param  contextSwitches 输出累计上下文切换次数。
 * @param  readyQueueMax   输出就绪队列峰值。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_GetSchedulingStats(uint32 *contextSwitches,
                                      uint32 *readyQueueMax);

/**
 * @brief  读取调度统计扩展指标。
 */
Std_ReturnType Scm_GetSchedulingStatsEx(Scm_SchedulingStatsType *pStats);

/**
 * @brief  读取任务运行统计。
 */
Std_ReturnType Scm_GetTaskStatistics(uint8 taskId,
                                     Scm_TaskStatType *pStat);

/**
 * @brief  读取 ISR 运行统计。
 */
Std_ReturnType Scm_GetIsrStatistics(uint8 irqId, Scm_IsrStatType *pStat);

/**
 * @brief  读取任务最大执行时间（微秒）。
 */
uint32 Scm_GetTaskMaxExecTime(uint8 taskId);

/**
 * @brief  读取任务栈使用率峰值（百分比）。
 */
uint8 Scm_GetStackPeakPercent(uint8 taskId);

/**
 * @brief  读取 ISR 栈使用率峰值（百分比）。
 */
uint8 Scm_GetIsrStackPeakPercent(void);

/**
 * @brief  读取最大 ISR 执行时间（微秒）。
 */
uint32 Scm_GetIsrMaxTimeUs(void);

/**
 * @brief  读取全量运行统计。
 */
Std_ReturnType Scm_GetStatistics(Scm_StatisticsType *pStatistics);

/**
 * @brief  转发读取 Dfs 的 DFX 计数。
 * @param  counterId 计数编号。
 * @param  value     输出计数值。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Scm_ReadDfxCounter(uint16 counterId, uint32 *value);

/**
 * @brief  读取性能采样。
 * @param  index  0 表示最新一次采样。
 * @param  cycles 输出 CPU 周期数（以 tick 增量近似）。
 * @return E_OK 表示该采样有效。
 */
Std_ReturnType Scm_GetPerfSample(uint8 index, uint32 *cycles);

/**
 * @brief  设置 CPU 负载上报阈值。
 * @param  percent 百分比（0..100）。
 * @return E_OK 表示设置成功。
 */
Std_ReturnType Scm_SetCpuLoadThreshold(uint8 percent);

/**
 * @brief  设置完整监控配置。
 */
Std_ReturnType Scm_SetConfig(const Scm_ConfigType *pConfig);

/**
 * @brief  读取当前监控配置。
 */
Std_ReturnType Scm_GetConfig(Scm_ConfigType *pConfig);

/**
 * @brief  内核钩子：累计空闲 tick。
 */
void Scm_IdleHook(uint32 idleTicks);

/**
 * @brief  内核钩子：累计总 tick。
 */
void Scm_TotalTicksHook(uint32 totalTicks);

/**
 * @brief  任务切换钩子：切入任务。
 */
void Scm_TaskSwitchInHook(uint8 taskId);

/**
 * @brief  任务切换钩子：切出任务并计算执行时间。
 */
void Scm_TaskSwitchOutHook(uint8 taskId);

/**
 * @brief  任务阻塞钩子：累计阻塞时间。
 */
void Scm_TaskBlockedHook(uint8 taskId, uint32 blockedUs);

/**
 * @brief  ISR 进入钩子。
 */
void Scm_IsrEnterHook(uint8 irqId);

/**
 * @brief  ISR 退出钩子并计算执行时间/嵌套深度。
 */
void Scm_IsrExitHook(uint8 irqId);

/**
 * @brief  序列化峰值/故障计数并写入 NV HAL。
 */
Std_ReturnType Scm_FlushPersistence(void);

/**
 * @brief  清空模拟 NV 存储（测试/出厂复位用）。
 */
Std_ReturnType Scm_FormatStorage(void);

/**
 * @brief  读取 XCP 可观测指标区指针与长度。
 */
const Scm_StatisticsType *Scm_GetXcpMetrics(uint32 *pLength);

/**
 * @brief  将 Scm 统计区注册到 XCP（只读地址 SCM_XCP_BASE_ADDRESS）。
 */
Std_ReturnType Scm_BindXcp(void);

/** @brief 上报 OS 保护错误并联动 DLT/Dem。 */
Std_ReturnType Scm_ReportProtectionError(uint32 errorCode, uint32 errorParam);
/** @brief 上报通用 DFX 事件到 DLT。 */
Std_ReturnType Scm_ReportDfxEvent(uint16 eventId, uint32 value);
/** @brief 暂存最新 DFX 错误快照元数据与内容。 */
Std_ReturnType Scm_StoreDfxSnapshot(const uint8 *pData, uint16 Length,
                                    uint32 Checksum);
/** @brief 读取 DFX 状态。 */
Std_ReturnType Scm_GetDfxStatus(Scm_DfxStatusType *pStatus);
/** @brief 读取 DFX 状态 XCP 映射区。 */
const Scm_DfxStatusType *Scm_GetDfxXcpMetrics(uint32 *pLength);
/** @brief 将 DFX 状态注册到 XCP。 */
Std_ReturnType Scm_BindDfxXcp(void);

/** @brief 读取版本信息。 */
void Scm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/*==============================================================================
 * HAL 弱钩子（目标板覆盖，主机侧提供模拟实现）
 *============================================================================*/
/** @brief HAL：累计空闲 tick 数。 */
uint32 Scm_Hal_GetIdleTicks(void);
/** @brief HAL：累计总 tick 数。 */
uint32 Scm_Hal_GetTotalTicks(void);
/** @brief HAL：指定中断的累计触发次数。 */
uint32 Scm_Hal_GetIsrCount(uint8 irqId);
/** @brief HAL：指定任务的栈使用字节数。 */
uint32 Scm_Hal_GetTaskStackUsage(uint8 taskId);
/** @brief HAL：累计上下文切换次数（调度统计扩展钩子）。 */
uint32 Scm_Hal_GetContextSwitchCount(void);
/** @brief HAL：就绪队列当前峰值（调度统计扩展钩子）。 */
uint32 Scm_Hal_GetReadyQueueMax(void);
/** @brief HAL：当前时间（微秒），用于任务/ISR 执行时间统计。 */
uint32 Scm_Hal_GetTimeUs(void);
/** @brief HAL：指定任务栈容量（字节）。 */
uint32 Scm_Hal_GetTaskStackSize(uint8 taskId);
/** @brief HAL：ISR 栈使用字节数。 */
uint32 Scm_Hal_GetIsrStackUsageBytes(void);
/** @brief HAL：ISR 栈容量（字节）。 */
uint32 Scm_Hal_GetIsrStackSize(void);
/** @brief HAL：累计抢占次数。 */
uint32 Scm_Hal_GetPreemptionCount(void);
/** @brief HAL：最大调度延迟（微秒）。 */
uint32 Scm_Hal_GetMaxScheduleLatencyUs(void);
/** @brief HAL：累计优先级反转次数。 */
uint32 Scm_Hal_GetPriorityInversionCount(void);
/** @brief HAL：读取 NV 持久化映像（长度 SCM_NV_IMAGE_SIZE）。 */
Std_ReturnType Scm_Hal_NvRead(uint8 *pBuffer, uint16 Length);
/** @brief HAL：写入 NV 持久化映像（长度 SCM_NV_IMAGE_SIZE）。 */
Std_ReturnType Scm_Hal_NvWrite(const uint8 *pBuffer, uint16 Length);

#ifdef __cplusplus
}
#endif

#endif /* SCM_H */
