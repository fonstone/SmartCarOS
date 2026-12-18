/**
 * @file    J1939Rm.c
 * @brief   J1939Rm 实现：优先级调度 + 带宽预算 + 取消/抢占统计。
 */

#include "J1939Rm.h"
#include "Det.h"

typedef struct J1939Rm_RequestType_tag {
    uint32 pgn;
    uint8  priority;
    uint8  destination;
    uint8  data[8];
    uint8  length;
    J1939Rm_StatusType status;
} J1939Rm_RequestType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static J1939Rm_RequestType J1939Rm_Queue[J1939RM_QUEUE_SIZE];
static J1939Rm_StatisticsType J1939Rm_Statistics;
static uint8 J1939Rm_BandwidthLimit;
static boolean J1939Rm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define J1939RM_WEAK    __attribute__((weak))
#else
#define J1939RM_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

J1939RM_WEAK Std_ReturnType J1939Rm_Hal_Transmit(uint32 pgn, uint8 priority,
                                                 uint8 destination,
                                                 const uint8 *data, uint8 length)
{
    (void)pgn;
    (void)priority;
    (void)destination;
    (void)data;
    (void)length;
    return E_OK;
}

void J1939Rm_Init(void)
{
    uint8 i;

    for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
        J1939Rm_Queue[i].pgn = 0UL;
        J1939Rm_Queue[i].priority = 6U;
        J1939Rm_Queue[i].destination = 0xFFU;
        J1939Rm_Queue[i].length = 0U;
        J1939Rm_Queue[i].status = J1939RM_STATUS_FREE;
    }
    J1939Rm_Statistics.SentFrames = 0UL;
    J1939Rm_Statistics.SentBytes = 0UL;
    J1939Rm_Statistics.FailedFrames = 0UL;
    J1939Rm_Statistics.Cancelled = 0UL;
    J1939Rm_Statistics.Preemptions = 0UL;
    J1939Rm_BandwidthLimit = J1939RM_DEFAULT_BANDWIDTH;
    J1939Rm_Initialized = TRUE;
}

void J1939Rm_MainFunction(void)
{
    uint8 sent = 0U;

    if (J1939Rm_Initialized == FALSE) {
        return;
    }
    while (sent < J1939Rm_BandwidthLimit) {
        uint8 i;
        uint8 best = J1939RM_QUEUE_SIZE;

        for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
            if (J1939Rm_Queue[i].status != J1939RM_STATUS_PENDING) {
                continue;
            }
            if ((best == J1939RM_QUEUE_SIZE) ||
                (J1939Rm_Queue[i].priority <
                 J1939Rm_Queue[best].priority)) {
                best = i;
            }
        }
        if (best >= J1939RM_QUEUE_SIZE) {
            break;
        }
        if (J1939Rm_Hal_Transmit(J1939Rm_Queue[best].pgn,
                                 J1939Rm_Queue[best].priority,
                                 J1939Rm_Queue[best].destination,
                                 J1939Rm_Queue[best].data,
                                 J1939Rm_Queue[best].length) == E_OK) {
            J1939Rm_Queue[best].status = J1939RM_STATUS_SENT;
            ++J1939Rm_Statistics.SentFrames;
            J1939Rm_Statistics.SentBytes += (uint32)J1939Rm_Queue[best].length;
        } else {
            J1939Rm_Queue[best].status = J1939RM_STATUS_FAILED;
            ++J1939Rm_Statistics.FailedFrames;
        }
        ++sent;
    }
}

Std_ReturnType J1939Rm_Request(uint32 pgn, uint8 priority, uint8 destination,
                               const uint8 *data, uint8 length)
{
    uint8 i;
    uint8 j;
    uint8 slot = J1939RM_QUEUE_SIZE;
    uint8 worst = J1939RM_QUEUE_SIZE;
    uint8 worstPriority = 0U;
    boolean preempt = FALSE;

    if (J1939Rm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (length > 8U) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (priority > 7U) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    /* 同 PGN 复用既有槽位，避免状态查询命中旧记录或重复发送。 */
    for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
        if ((J1939Rm_Queue[i].pgn == pgn) &&
            (J1939Rm_Queue[i].status != J1939RM_STATUS_FREE)) {
            slot = i;
            break;
        }
    }
    /* 抢占统计：存在更低优先级（数值更大）的待发请求。 */
    for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
        if ((J1939Rm_Queue[i].status == J1939RM_STATUS_PENDING) &&
            (J1939Rm_Queue[i].pgn != pgn) &&
            (J1939Rm_Queue[i].priority > priority)) {
            preempt = TRUE;
            break;
        }
    }
    if (slot >= J1939RM_QUEUE_SIZE) {
        for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
            if (J1939Rm_Queue[i].status == J1939RM_STATUS_FREE) {
                slot = i;
                break;
            }
        }
    }
    if (slot >= J1939RM_QUEUE_SIZE) {
        for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
            if ((J1939Rm_Queue[i].status == J1939RM_STATUS_SENT) ||
                (J1939Rm_Queue[i].status == J1939RM_STATUS_FAILED)) {
                slot = i;
                break;
            }
        }
    }
    if (slot >= J1939RM_QUEUE_SIZE) {
        /* 队列全为待发：仅高优先级请求可抢占最低优先级槽位。 */
        for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
            if (J1939Rm_Queue[i].status == J1939RM_STATUS_PENDING) {
                if ((worst >= J1939RM_QUEUE_SIZE) ||
                    (J1939Rm_Queue[i].priority > worstPriority)) {
                    worst = i;
                    worstPriority = J1939Rm_Queue[i].priority;
                }
            }
        }
        if ((worst >= J1939RM_QUEUE_SIZE) || (priority >= worstPriority)) {
            return E_NOT_OK;
        }
        slot = worst;
        preempt = TRUE;
    }
    J1939Rm_Queue[slot].pgn = pgn;
    J1939Rm_Queue[slot].priority = priority;
    J1939Rm_Queue[slot].destination = destination;
    J1939Rm_Queue[slot].length = length;
    for (j = 0U; j < length; ++j) {
        J1939Rm_Queue[slot].data[j] = data[j];
    }
    J1939Rm_Queue[slot].status = J1939RM_STATUS_PENDING;
    if (preempt == TRUE) {
        ++J1939Rm_Statistics.Preemptions;
    }
    return E_OK;
}

Std_ReturnType J1939Rm_Cancel(uint32 pgn)
{
    uint8 i;

    if (J1939Rm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_CANCEL_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
        if ((J1939Rm_Queue[i].pgn == pgn) &&
            (J1939Rm_Queue[i].status == J1939RM_STATUS_PENDING)) {
            J1939Rm_Queue[i].status = J1939RM_STATUS_FREE;
            J1939Rm_Queue[i].length = 0U;
            ++J1939Rm_Statistics.Cancelled;
            return E_OK;
        }
    }
    BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_CANCEL_TRANSMIT,
                   BSW_E_PARAM_ID);
    return E_NOT_OK;
}

J1939Rm_StatusType J1939Rm_GetStatus(uint32 pgn)
{
    uint8 i;

    if (J1939Rm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return J1939RM_STATUS_FREE;
    }
    for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
        if ((J1939Rm_Queue[i].pgn == pgn) &&
            (J1939Rm_Queue[i].status != J1939RM_STATUS_FREE)) {
            return J1939Rm_Queue[i].status;
        }
    }
    return J1939RM_STATUS_FREE;
}

Std_ReturnType J1939Rm_SetBandwidthLimit(uint8 maxFramesPerCycle)
{
    if ((J1939Rm_Initialized == FALSE) || (maxFramesPerCycle == 0U) ||
        (maxFramesPerCycle > J1939RM_QUEUE_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_SET_MODE,
                       (J1939Rm_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                      : BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    J1939Rm_BandwidthLimit = maxFramesPerCycle;
    return E_OK;
}

Std_ReturnType J1939Rm_GetStatistics(J1939Rm_StatisticsType *stats)
{
    if ((J1939Rm_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_GET_MODE,
                       (J1939Rm_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                      : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = J1939Rm_Statistics;
    return E_OK;
}

void J1939Rm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_J1939RM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
