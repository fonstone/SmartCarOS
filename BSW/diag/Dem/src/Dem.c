/**
 * @file    Dem.c
 * @brief   Dem 实现：事件去抖 + DTC 状态机 + 老化 + 冻结帧 + NvM 持久化。
 */

#include "Dem.h"
#include "FiM.h"
#include "Det.h"

#define DEM_DEFAULT_DEBOUNCE_STEP   ((uint16)1U)
#define DEM_DEFAULT_DEBOUNCE_MAX    ((uint16)3U)
#define DEM_DEFAULT_DEBOUNCE_MIN    ((uint16)0U)
#define DEM_DEFAULT_AGING_CYCLE     ((uint8)20U)
#define DEM_STATUS_INITIAL          ((uint8)(DEM_STATUS_TEST_NOT_COMPLETED_SINCE_LAST_CLEAR | \
                                             DEM_STATUS_TEST_NOT_COMPLETED_THIS_OPERATION_CYCLE))
#define DEM_STATUS_FAILURE_MASK     ((uint8)0xAFU)
#define DEM_DTC_ALL                 ((uint32)0xFFFFFFFFUL)
#define DEM_NVM_MAGIC               ((uint32)0x44454D31UL) /* 'DEM1' */
#define DEM_DEFAULT_EVENT(dtc) \
    { (dtc), 1U, DEM_DEFAULT_DEBOUNCE_STEP, DEM_DEFAULT_DEBOUNCE_MAX, \
      DEM_DEFAULT_DEBOUNCE_MIN, DEM_DEFAULT_AGING_CYCLE, TRUE, 1U, 1U }

/** @brief 单个事件运行时状态。 */
typedef struct Dem_EventType_tag {
    uint8   status;                          /**< UDS DTC 状态字节。 */
    sint16   debounceCounter;                 /**< 去抖计数（0..debounceMax）。 */
    uint8   failureCount;                    /**< 累计失败次数。 */
    uint8   agingCounter;                    /**< 老化计数。 */
    uint32  failureTime;                     /**< 最近确认故障时间戳。 */
    uint8   freezeFrame[DEM_FREEZE_FRAME_SIZE];
    boolean freezeFrameValid;
} Dem_EventType;

/** @brief 事件配置（DTC、去抖、老化、冻结帧与扩展数据）。 */
typedef struct Dem_EventConfigType_tag {
    uint32 dtc;
    uint8  eventPriority;
    uint16 debounceStep;
    uint16 debounceMax;
    uint16 debounceMin;
    uint8  agingCycle;
    boolean supportFreezeFrame;
    uint8  freezeFrameNum;
    uint8  extendedDataNum;
} Dem_EventConfigType;

/**
 * @brief NvM 块 1 镜像（8 字节，与 NvM 配置的块长度一致）。
 *
 * DTC 列表本身是静态配置，动态状态以位图持久化：
 * confirmedMask 保存 confirmedDTC，failedMask 保存 testFailed / pending。
 */
typedef struct Dem_NvDataType_tag {
    uint32 magic;
    uint16 confirmedMask;
    uint16 failedMask;
} Dem_NvDataType;

/* NvM 由存储栈提供；此处仅声明本模块使用的最小接口。 */
extern Std_ReturnType NvM_ReadBlock(uint16 blockId, void *data);
extern Std_ReturnType NvM_WriteBlock(uint16 blockId, const void *data);

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief 16 个事件与 DTC 的映射表。 */
static const Dem_EventConfigType Dem_EventConfig[DEM_NUM_EVENTS] = {
    DEM_DEFAULT_EVENT(0x0A0101UL), DEM_DEFAULT_EVENT(0x0A0202UL),
    DEM_DEFAULT_EVENT(0x0A0303UL), DEM_DEFAULT_EVENT(0x0A0404UL),
    DEM_DEFAULT_EVENT(0x0B0101UL), DEM_DEFAULT_EVENT(0x0B0202UL),
    DEM_DEFAULT_EVENT(0x0C0101UL), DEM_DEFAULT_EVENT(0x0C0202UL),
    DEM_DEFAULT_EVENT(0x100101UL), DEM_DEFAULT_EVENT(0x100202UL),
    DEM_DEFAULT_EVENT(0x200101UL), DEM_DEFAULT_EVENT(0x200202UL),
    DEM_DEFAULT_EVENT(0x300101UL), DEM_DEFAULT_EVENT(0x300202UL),
    DEM_DEFAULT_EVENT(0x400101UL), DEM_DEFAULT_EVENT(0x400202UL)
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Dem_EventType Dem_Events[DEM_NUM_EVENTS];
static Dem_NvDataType Dem_NvData;
static uint32 Dem_TimeStamp;
static uint8  Dem_WriteRetry;
static uint16 Dem_RestoreWait;
static boolean Dem_RestorePending;
static boolean Dem_Dirty;
static boolean Dem_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  按 DTC 值查找事件索引。
 */
static boolean Dem_FindDtc(uint32 dtc, uint8 *index)
{
    uint8 i;

    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        if (Dem_EventConfig[i].dtc == dtc) {
            *index = i;
            return TRUE;
        }
    }
    return FALSE;
}

/**
 * @brief  复位单个事件的全部运行时数据。
 */
static void Dem_ClearEvent(Dem_EventType *event)
{
    uint8 i;

    event->status = DEM_STATUS_INITIAL;
    event->debounceCounter = 0;
    event->failureCount = 0U;
    event->agingCounter = 0U;
    event->failureTime = 0UL;
    event->freezeFrameValid = FALSE;
    for (i = 0U; i < DEM_FREEZE_FRAME_SIZE; ++i) {
        event->freezeFrame[i] = 0U;
    }
}

/**
 * @brief  按去抖结果推进事件状态机。
 */
static void Dem_ProcessResult(Dem_EventType *event, uint16 eventId,
                              boolean failed)
{
    const Dem_EventConfigType *cfg = &Dem_EventConfig[eventId];
    uint8 oldStatus = event->status;
    sint16 step = (sint16)cfg->debounceStep;

    if (step <= 0) {
        step = 1;
    }

    if (failed == TRUE) {
        if (event->debounceCounter < (sint16)cfg->debounceMax) {
            event->debounceCounter = (sint16)(event->debounceCounter + step);
            if (event->debounceCounter > (sint16)cfg->debounceMax) {
                event->debounceCounter = (sint16)cfg->debounceMax;
            }
        }

        /* 测试已完成：清未完成位，首次失败立即置 pending。 */
        event->status &= (uint8)(~DEM_STATUS_TEST_NOT_COMPLETED_SINCE_LAST_CLEAR);
        event->status &= (uint8)(~DEM_STATUS_TEST_NOT_COMPLETED_THIS_OPERATION_CYCLE);
        event->status |= DEM_STATUS_PENDING_DTC;

        if (event->debounceCounter >= (sint16)cfg->debounceMax) {
            event->status |= DEM_STATUS_TEST_FAILED;
            event->status |= DEM_STATUS_TEST_FAILED_THIS_OPERATION_CYCLE;
            event->status |= DEM_STATUS_TEST_FAILED_SINCE_LAST_CLEAR;

            if ((event->status & DEM_STATUS_CONFIRMED_DTC) == 0U) {
                event->status |= DEM_STATUS_CONFIRMED_DTC;
                event->status |= DEM_STATUS_WARNING_INDICATOR_REQUESTED;
                if (cfg->supportFreezeFrame == TRUE) {
                    event->freezeFrame[0] = (uint8)event->debounceCounter;
                    event->freezeFrame[1] = event->failureCount;
                    event->freezeFrame[2] = (uint8)(Dem_TimeStamp & 0xFFU);
                    event->freezeFrame[3] = event->status;
                    event->freezeFrameValid = TRUE;
                    event->failureTime = Dem_TimeStamp;
                }
            }

            if (event->failureCount < 0xFFU) {
                ++event->failureCount;
            }
            event->agingCounter = 0U;
        }
    } else {
        if (event->debounceCounter > (sint16)cfg->debounceMin) {
            if (event->debounceCounter > step) {
                event->debounceCounter = (sint16)(event->debounceCounter - step);
            } else {
                event->debounceCounter = (sint16)cfg->debounceMin;
            }
        }

        event->status &= (uint8)(~DEM_STATUS_TEST_NOT_COMPLETED_SINCE_LAST_CLEAR);
        event->status &= (uint8)(~DEM_STATUS_TEST_NOT_COMPLETED_THIS_OPERATION_CYCLE);

        if (event->debounceCounter <= (sint16)cfg->debounceMin) {
            event->status &= (uint8)(~DEM_STATUS_TEST_FAILED);
            if ((event->status & DEM_STATUS_CONFIRMED_DTC) != 0U) {
                if (event->agingCounter < cfg->agingCycle) {
                    ++event->agingCounter;
                }
                if (event->agingCounter >= cfg->agingCycle) {
                    event->status &= (uint8)(~DEM_STATUS_CONFIRMED_DTC);
                    event->status &= (uint8)(~DEM_STATUS_PENDING_DTC);
                    event->status &= (uint8)(~DEM_STATUS_TEST_FAILED_SINCE_LAST_CLEAR);
                    event->status &= (uint8)(~DEM_STATUS_WARNING_INDICATOR_REQUESTED);
                    event->agingCounter = 0U;
                    event->failureCount = 0U;
                    event->freezeFrameValid = FALSE;
                }
            } else {
                event->status &= (uint8)(~DEM_STATUS_PENDING_DTC);
            }
        }
    }

    if (event->status != oldStatus) {
        Dem_Dirty = TRUE;
        FiM_EventStatusUpdate((Dem_EventIdType)eventId, event->status);
    }
}

/**
 * @brief  把 RAM 事件状态压缩为 NvM 位图镜像。
 */
static void Dem_BuildNvData(void)
{
    uint8 i;
    uint16 confirmedMask = 0U;
    uint16 failedMask = 0U;

    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        if ((Dem_Events[i].status & DEM_STATUS_CONFIRMED_DTC) != 0U) {
            confirmedMask |= (uint16)(1UL << i);
        }
        if ((Dem_Events[i].status & (DEM_STATUS_TEST_FAILED |
                                     DEM_STATUS_PENDING_DTC)) != 0U) {
            failedMask |= (uint16)(1UL << i);
        }
    }

    Dem_NvData.magic = DEM_NVM_MAGIC;
    Dem_NvData.confirmedMask = confirmedMask;
    Dem_NvData.failedMask = failedMask;
}

/**
 * @brief  把 NvM 位图合并到事件状态。
 */
static void Dem_ApplyNvData(void)
{
    uint8 i;
    uint16 bit;

    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        bit = (uint16)(1UL << i);

        if ((Dem_NvData.confirmedMask & bit) != 0U) {
            Dem_Events[i].status |= DEM_STATUS_CONFIRMED_DTC;
            Dem_Events[i].status |= DEM_STATUS_WARNING_INDICATOR_REQUESTED;
            Dem_Events[i].status &= (uint8)(~DEM_STATUS_TEST_NOT_COMPLETED_SINCE_LAST_CLEAR);
            Dem_Events[i].status &= (uint8)(~DEM_STATUS_TEST_NOT_COMPLETED_THIS_OPERATION_CYCLE);
        }
        if ((Dem_NvData.failedMask & bit) != 0U) {
            Dem_Events[i].status |= DEM_STATUS_TEST_FAILED;
            Dem_Events[i].status |= DEM_STATUS_TEST_FAILED_SINCE_LAST_CLEAR;
            Dem_Events[i].status |= DEM_STATUS_PENDING_DTC;
            Dem_Events[i].status &= (uint8)(~DEM_STATUS_TEST_NOT_COMPLETED_SINCE_LAST_CLEAR);
            Dem_Events[i].status &= (uint8)(~DEM_STATUS_TEST_NOT_COMPLETED_THIS_OPERATION_CYCLE);
        }
    }
}

void Dem_Init(void)
{
    uint8 i;
    Std_ReturnType result;

    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        Dem_ClearEvent(&Dem_Events[i]);
    }
    Dem_TimeStamp = 0U;
    Dem_Dirty = FALSE;
    Dem_WriteRetry = 0U;
    Dem_RestoreWait = 0U;

    /* NvM 块 1 为 8 字节异步读；数据在随后的 MainFunction 中合并。 */
    Dem_NvData.magic = 0UL;
    result = NvM_ReadBlock(DEM_NVM_BLOCK_ID, &Dem_NvData);
    Dem_RestorePending = (result == E_OK) ? TRUE : FALSE;

    /* 同步实现（含主机桩）已把数据复制到镜像中，可直接合并。 */
    if ((result == E_OK) && (Dem_NvData.magic == DEM_NVM_MAGIC)) {
        Dem_ApplyNvData();
        Dem_RestorePending = FALSE;
    }

    /* 新的运行循环：清除“本循环失败”位。 */
    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        Dem_Events[i].status &= (uint8)(~DEM_STATUS_TEST_FAILED_THIS_OPERATION_CYCLE);
    }

    Dem_Dirty = FALSE;
    Dem_Initialized = TRUE;
}

void Dem_DeInit(void)
{
    Dem_Initialized = FALSE;
    Dem_Dirty = FALSE;
    Dem_RestorePending = FALSE;
}

void Dem_MainFunction(void)
{
    if (Dem_Initialized == FALSE) {
        return;
    }

    ++Dem_TimeStamp;

    if (Dem_RestorePending == TRUE) {
        if (Dem_Dirty == TRUE) {
            /* 恢复完成前已有新事件，保留实时状态。 */
            Dem_RestorePending = FALSE;
        } else if (Dem_NvData.magic == DEM_NVM_MAGIC) {
            Dem_ApplyNvData();
            Dem_RestorePending = FALSE;
        } else {
            ++Dem_RestoreWait;
            if (Dem_RestoreWait >= 100U) {
                Dem_RestorePending = FALSE;
            }
        }
    } else if (Dem_Dirty == TRUE) {
        if (Dem_WriteRetry > 0U) {
            --Dem_WriteRetry;
        } else {
            Dem_BuildNvData();
            if (NvM_WriteBlock(DEM_NVM_BLOCK_ID, &Dem_NvData) == E_OK) {
                Dem_Dirty = FALSE;
                Dem_WriteRetry = 0U;
            } else {
                Dem_WriteRetry = 10U;
            }
        }
    } else {
        /* 无待持久化数据。 */
    }
}

Std_ReturnType Dem_ReportErrorStatus(uint16 EventId, uint8 EventStatus)
{
    boolean failed;

    if (Dem_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (EventId >= (uint16)DEM_NUM_EVENTS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (EventStatus > DEM_EVENT_STATUS_PREFAILED) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_RECEIVE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    failed = ((EventStatus == DEM_EVENT_STATUS_FAILED) ||
              (EventStatus == DEM_EVENT_STATUS_PREFAILED)) ? TRUE : FALSE;

    Dem_ProcessResult(&Dem_Events[EventId], EventId, failed);
    return E_OK;
}

Std_ReturnType Dem_GetEventStatus(uint16 EventId, uint8 *status)
{
    if (Dem_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (EventId >= (uint16)DEM_NUM_EVENTS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (status == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    *status = Dem_Events[EventId].status;
    return E_OK;
}

Std_ReturnType Dem_GetNumberOfDTC(uint16 *count)
{
    uint8 i;
    uint16 number = 0U;

    if (Dem_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (count == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        if ((Dem_Events[i].status & DEM_STATUS_FAILURE_MASK) != 0U) {
            ++number;
        }
    }

    *count = number;
    return E_OK;
}

Std_ReturnType Dem_GetDTCByIndex(uint8 index, uint32 *dtc, uint8 *status)
{
    if (Dem_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((index >= DEM_NUM_EVENTS) || (dtc == NULL_PTR) || (status == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    *dtc = Dem_EventConfig[index].dtc;
    *status = Dem_Events[index].status;
    return E_OK;
}

Std_ReturnType Dem_ClearDTC(uint32 dtc)
{
    uint8 i;
    uint8 index;
    boolean found = FALSE;

    if (Dem_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_SET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    if (dtc == DEM_DTC_ALL) {
        for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
            Dem_ClearEvent(&Dem_Events[i]);
            FiM_EventStatusUpdate((Dem_EventIdType)i, Dem_Events[i].status);
        }
        found = TRUE;
    } else if (Dem_FindDtc(dtc, &index) == TRUE) {
        Dem_ClearEvent(&Dem_Events[index]);
        FiM_EventStatusUpdate((Dem_EventIdType)index, Dem_Events[index].status);
        found = TRUE;
    } else {
        found = FALSE;
    }

    if (found == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    Dem_Dirty = TRUE;
    return E_OK;
}

Std_ReturnType Dem_ClearDtc(uint32 dtc)
{
    return Dem_ClearDTC(dtc);
}

void Dem_CycleEnd(void)
{
    uint8 i;
    uint8 oldStatus;
    uint8 status;

    if (Dem_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return;
    }

    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        Dem_EventType *event = &Dem_Events[i];
        const Dem_EventConfigType *cfg = &Dem_EventConfig[i];

        oldStatus = event->status;
        status = (uint8)(event->status &
                         (uint8)(~DEM_STATUS_TEST_FAILED_THIS_OPERATION_CYCLE));
        if (((status & DEM_STATUS_CONFIRMED_DTC) != 0U) &&
            ((status & DEM_STATUS_TEST_FAILED) == 0U)) {
            if (event->agingCounter < cfg->agingCycle) {
                ++event->agingCounter;
            }
            if (event->agingCounter >= cfg->agingCycle) {
                status &= (uint8)(~DEM_STATUS_CONFIRMED_DTC);
                status &= (uint8)(~DEM_STATUS_PENDING_DTC);
                status &= (uint8)(~DEM_STATUS_TEST_FAILED_SINCE_LAST_CLEAR);
                status &= (uint8)(~DEM_STATUS_WARNING_INDICATOR_REQUESTED);
                event->agingCounter = 0U;
                event->failureCount = 0U;
                event->freezeFrameValid = FALSE;
            }
        }
        event->status = status;
        if (event->status != oldStatus) {
            Dem_Dirty = TRUE;
            FiM_EventStatusUpdate((Dem_EventIdType)i, event->status);
        }
    }
}

Std_ReturnType Dem_GetDTCStatus(uint32 dtc, uint8 *status)
{
    uint8 index;

    if (Dem_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (status == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Dem_FindDtc(dtc, &index) == FALSE) {
        return E_NOT_OK;
    }

    *status = Dem_Events[index].status;
    return E_OK;
}

Std_ReturnType Dem_GetFreezeFrame(uint16 EventId, uint8 *buffer, uint8 length)
{
    uint8 i;
    Dem_EventType *event;

    if (Dem_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (EventId >= (uint16)DEM_NUM_EVENTS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((buffer == NULL_PTR) || (length < DEM_FREEZE_FRAME_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    event = &Dem_Events[EventId];
    if (event->freezeFrameValid == FALSE) {
        return E_NOT_OK;
    }

    for (i = 0U; i < DEM_FREEZE_FRAME_SIZE; ++i) {
        buffer[i] = event->freezeFrame[i];
    }
    return E_OK;
}

Std_ReturnType Dem_GetFreezeFrameData(uint32 DtcCode, uint8 FrameNum,
                                      uint8 *pData, uint16 *pDataLen)
{
    uint8 index;
    uint8 i;
    Dem_EventType *event;

    if ((Dem_Initialized == FALSE) || (pData == NULL_PTR) ||
        (pDataLen == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Dem_FindDtc(DtcCode, &index) == FALSE) ||
        (FrameNum > Dem_EventConfig[index].freezeFrameNum)) {
        return E_NOT_OK;
    }
    event = &Dem_Events[index];
    if (event->freezeFrameValid == FALSE) {
        return E_NOT_OK;
    }
    for (i = 0U; i < DEM_FREEZE_FRAME_SIZE; ++i) {
        pData[i] = event->freezeFrame[i];
    }
    *pDataLen = (uint16)DEM_FREEZE_FRAME_SIZE;
    return E_OK;
}

Std_ReturnType Dem_GetExtendedData(uint32 DtcCode, uint8 *pData,
                                   uint8 *pDataLen)
{
    uint8 index;
    Dem_EventType *event;

    if ((Dem_Initialized == FALSE) || (pData == NULL_PTR) ||
        (pDataLen == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Dem_FindDtc(DtcCode, &index) == FALSE) {
        return E_NOT_OK;
    }
    event = &Dem_Events[index];
    pData[0] = event->failureCount;
    pData[1] = event->agingCounter;
    pData[2] = (uint8)(event->failureTime & 0xFFU);
    pData[3] = event->status;
    *pDataLen = 4U;
    return E_OK;
}

void Dem_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DEM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_DEM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
