/**
 * @file    J1939Rm.h
 * @brief   SmartCarOs J1939 请求/资源管理（Request Manager / Resource Management）。
 *
 * 静态请求队列：按 J1939 优先级（数值越小优先级越高）调度发送，支持每周期
 * 带宽预算、请求取消、抢占统计与发送统计。
 */

#ifndef J1939RM_H
#define J1939RM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define J1939RM_QUEUE_SIZE              ((uint8)4U)
#define J1939RM_DEFAULT_BANDWIDTH       ((uint8)4U)

/** @brief 请求状态。 */
typedef uint8 J1939Rm_StatusType;
#define J1939RM_STATUS_FREE     ((J1939Rm_StatusType)0U)
#define J1939RM_STATUS_PENDING  ((J1939Rm_StatusType)1U)
#define J1939RM_STATUS_SENT     ((J1939Rm_StatusType)2U)
#define J1939RM_STATUS_FAILED   ((J1939Rm_StatusType)3U)

/** @brief 统计。 */
typedef struct J1939Rm_StatisticsType_tag {
    uint32 SentFrames;
    uint32 SentBytes;
    uint32 FailedFrames;
    uint32 Cancelled;
    uint32 Preemptions;
} J1939Rm_StatisticsType;

void J1939Rm_Init(void);
void J1939Rm_MainFunction(void);
Std_ReturnType J1939Rm_Request(uint32 pgn, uint8 priority, uint8 destination,
                               const uint8 *data, uint8 length);
Std_ReturnType J1939Rm_Cancel(uint32 pgn);
J1939Rm_StatusType J1939Rm_GetStatus(uint32 pgn);
Std_ReturnType J1939Rm_SetBandwidthLimit(uint8 maxFramesPerCycle);
Std_ReturnType J1939Rm_GetStatistics(J1939Rm_StatisticsType *stats);
void J1939Rm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/* 目标板 HAL：发送 J1939 请求（弱符号）。 */
Std_ReturnType J1939Rm_Hal_Transmit(uint32 pgn, uint8 priority, uint8 destination,
                                    const uint8 *data, uint8 length);

#ifdef __cplusplus
}
#endif

#endif /* J1939RM_H */
