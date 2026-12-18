/**
 * @file    Dem.c
 * @brief   Dem 实现：事件去抖 + DTC 状态机 + 老化 + 冻结帧 + NvM 持久化。
 */

#include "Dem.h"
#include "FiM.h"
#include "NvM.h"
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
#define DEM_NVM_EVENT_BASE          ((uint16)9U)
#define DEM_NVM_EVENT_SIZE          ((uint8)12U)
#define DEM_NVM_BLOCK1_MASK         ((uint32)0x00000001UL)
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
static uint8 Dem_EventNvImages[DEM_NUM_EVENTS][DEM_NVM_EVENT_SIZE];
static boolean Dem_EventTouched[DEM_NUM_EVENTS];
static boolean Dem_EventDirty[DEM_NUM_EVENTS];
static uint32 Dem_WriteMask;
static uint32 Dem_TimeStamp;
static uint8  Dem_WriteRetry;
static uint16 Dem_RestoreWait;
static boolean Dem_RestorePending;
static boolean Dem_WritePending;
static boolean Dem_Block1Dirty;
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
 * @brief  把单个事件打包为 12 字节 NvM 记录。
 */
static void Dem_PackEvent(uint8 *image, const Dem_EventType *event)
{
    uint8 debounce = (uint8)event->debounceCounter;

    if (debounce > 0x7FU) {
        debounce = 0x7FU;
    }
    if (event->freezeFrameValid == TRUE) {
        debounce = (uint8)(debounce | 0x80U);
    }
    image[0] = event->status;
    image[1] = debounce;
    image[2] = event->failureCount;
    image[3] = event->agingCounter;
    image[4] = (uint8)(event->failureTime & 0xFFU);
    image[5] = (uint8)((event->failureTime >> 8U) & 0xFFU);
    image[6] = (uint8)((event->failureTime >> 16U) & 0xFFU);
    image[7] = (uint8)((event->failureTime >> 24U) & 0xFFU);
    image[8] = event->freezeFrame[0];
    image[9] = event->freezeFrame[1];
    image[10] = event->freezeFrame[2];
    image[11] = event->freezeFrame[3];
}

/**
 * @brief  从 NvM 记录恢复事件；merge=TRUE 时保留恢复前本地新事件。
 */
static void Dem_UnpackEvent(const uint8 *image, Dem_EventType *event,
                            boolean merge)
{
    uint32 failureTime = (uint32)image[4] |
                         ((uint32)image[5] << 8U) |
                         ((uint32)image[6] << 16U) |
                         ((uint32)image[7] << 24U);

    if (merge == FALSE) {
        event->status = (uint8)(image[0] &
                                (uint8)(~DEM_STATUS_TEST_FAILED_THIS_OPERATION_CYCLE));
        event->debounceCounter = (sint16)(image[1] & 0x7FU);
        event->failureCount = image[2];
        event->agingCounter = image[3];
        event->failureTime = failureTime;
        event->freezeFrame[0] = image[8];
        event->freezeFrame[1] = image[9];
        event->freezeFrame[2] = image[10];
        event->freezeFrame[3] = image[11];
        event->freezeFrameValid =
            ((image[1] & 0x80U) != 0U) ? TRUE : FALSE;
    } else {
        uint8 persisted = (uint8)(image[0] &
            (DEM_STATUS_TEST_FAILED | DEM_STATUS_PENDING_DTC |
             DEM_STATUS_CONFIRMED_DTC | DEM_STATUS_TEST_FAILED_SINCE_LAST_CLEAR |
             DEM_STATUS_WARNING_INDICATOR_REQUESTED));

        event->status |= persisted;
        if ((event->freezeFrameValid == FALSE) &&
            ((image[1] & 0x80U) != 0U)) {
            event->freezeFrame[0] = image[8];
            event->freezeFrame[1] = image[9];
            event->freezeFrame[2] = image[10];
            event->freezeFrame[3] = image[11];
            event->freezeFrameValid = TRUE;
            event->failureTime = failureTime;
        }
        if (event->failureCount < image[2]) {
            event->failureCount = image[2];
        }
        if ((event->failureTime == 0UL) && (failureTime != 0UL)) {
            event->failureTime = failureTime;
        }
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
    sint16 oldDebounce = event->debounceCounter;
    uint8 oldFailure = event->failureCount;
    uint8 oldAging = event->agingCounter;
    boolean oldFreeze = event->freezeFrameValid;
    sint16 step = (sint16)cfg->debounceStep;

    if (step <= 0) {
        step = 1;
    }
    Dem_EventTouched[eventId] = TRUE;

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

            if (event->failureCount < 0xFFU) {
                ++event->failureCount;
            }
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
            if ((event->status & DEM_STATUS_CONFIRMED_DTC) == 0U) {
                event->status &= (uint8)(~DEM_STATUS_PENDING_DTC);
            }
        }
    }

    if ((event->status != oldStatus) ||
        (event->debounceCounter != oldDebounce) ||
        (event->failureCount != oldFailure) ||
        (event->agingCounter != oldAging) ||
        (event->freezeFrameValid != oldFreeze)) {
        Dem_Dirty = TRUE;
        Dem_Block1Dirty = TRUE;
        Dem_EventDirty[eventId] = TRUE;
        if (event->status != oldStatus) {
            FiM_EventStatusUpdate((Dem_EventIdType)eventId, event->status);
        }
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
        uint8 oldStatus = Dem_Events[i].status;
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
        if (Dem_Events[i].status != oldStatus) {
            FiM_EventStatusUpdate((Dem_EventIdType)i, Dem_Events[i].status);
        }
    }
}

static uint16 Dem_Crc16(const uint8 *data, uint16 length)
{
    uint16 crc = 0xFFFFU;
    uint16 i;
    uint8 bit;

    for (i = 0U; i < length; ++i) {
        crc = (uint16)(crc ^ ((uint16)data[i] << 8U));
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x8000U) != 0U) {
                crc = (uint16)((uint16)(crc << 1U) ^ 0x1021U);
            } else {
                crc = (uint16)(crc << 1U);
            }
        }
    }
    return crc;
}

static void Dem_RestoreEventRecords(void)
{
    uint8 i;

    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        uint8 image[NVM_CFG_IMAGE_LENGTH];
        uint16 storedCrc;
        uint16 computedCrc;
        uint8 oldStatus;
        boolean touched;

        if (MemIf_Read(MEMIF_DEVICE_FEE,
                       (uint16)(DEM_NVM_EVENT_BASE + i), 0U, image,
                       (uint16)NVM_CFG_IMAGE_LENGTH) != E_OK) {
            continue;
        }
        storedCrc = (uint16)((uint16)image[12] |
                             ((uint16)image[13] << 8U));
        computedCrc = Dem_Crc16(image, (uint16)DEM_NVM_EVENT_SIZE);
        if (storedCrc != computedCrc) {
            continue;
        }
        oldStatus = Dem_Events[i].status;
        touched = Dem_EventTouched[i];
        Dem_UnpackEvent(image, &Dem_Events[i], touched);
        if ((Dem_Events[i].status != oldStatus) && (touched == TRUE)) {
            Dem_Dirty = TRUE;
            Dem_Block1Dirty = TRUE;
            Dem_EventDirty[i] = TRUE;
        }
        if (Dem_Events[i].status != oldStatus) {
            FiM_EventStatusUpdate((Dem_EventIdType)i, Dem_Events[i].status);
        }
    }
}

static boolean Dem_RestoreActive(void)
{
    return Dem_RestorePending;
}

static boolean Dem_EventDirtyAny(void)
{
    uint8 i;

    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        if (Dem_EventDirty[i] == TRUE) {
            return TRUE;
        }
    }
    return FALSE;
}

static boolean Dem_StartWrite(void)
{
    uint8 i;
    boolean allOk = TRUE;
    boolean queued = FALSE;

    Dem_BuildNvData();
    if (NvM_WriteBlock(DEM_NVM_BLOCK_ID, &Dem_NvData) == E_OK) {
        Dem_WriteMask |= DEM_NVM_BLOCK1_MASK;
        Dem_Block1Dirty = FALSE;
        queued = TRUE;
    } else {
        allOk = FALSE;
    }
    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        if (Dem_EventDirty[i] == TRUE) {
            Dem_PackEvent(Dem_EventNvImages[i], &Dem_Events[i]);
            if (NvM_WriteBlock((uint16)(DEM_NVM_EVENT_BASE + i),
                               Dem_EventNvImages[i]) == E_OK) {
                Dem_WriteMask |= (1UL << (i + 1U));
                Dem_EventDirty[i] = FALSE;
                queued = TRUE;
            } else {
                allOk = FALSE;
            }
        }
    }
    if (queued == TRUE) {
        Dem_WritePending = TRUE;
    }
    if (allOk == FALSE) {
        Dem_WriteRetry = 10U;
        Dem_Dirty = TRUE;
    } else {
        Dem_WriteRetry = 0U;
    }
    return allOk;
}

static void Dem_CheckWriteCompletion(void)
{
    uint8 i;
    boolean anyPending = FALSE;
    boolean anyFailed = FALSE;

    if ((Dem_WriteMask & DEM_NVM_BLOCK1_MASK) != 0UL) {
        uint8 result = NVM_REQ_NOT_OK;

        if ((NvM_GetErrorStatus(DEM_NVM_BLOCK_ID, &result) == E_OK) &&
            (result != NVM_REQ_PENDING)) {
            if (result != NVM_REQ_OK) {
                anyFailed = TRUE;
                Dem_Block1Dirty = TRUE;
            }
            Dem_WriteMask &= ~DEM_NVM_BLOCK1_MASK;
        } else if (result == NVM_REQ_PENDING) {
            anyPending = TRUE;
        } else {
            anyFailed = TRUE;
            Dem_Block1Dirty = TRUE;
            Dem_WriteMask &= ~DEM_NVM_BLOCK1_MASK;
        }
    }
    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        uint32 bit = (1UL << (i + 1U));

        if ((Dem_WriteMask & bit) == 0UL) {
            continue;
        }
        {
            uint8 result = NVM_REQ_NOT_OK;

            if ((NvM_GetErrorStatus((uint16)(DEM_NVM_EVENT_BASE + i),
                                    &result) == E_OK) &&
                (result != NVM_REQ_PENDING)) {
                if (result != NVM_REQ_OK) {
                    anyFailed = TRUE;
                    Dem_EventDirty[i] = TRUE;
                }
                Dem_WriteMask &= ~bit;
            } else if (result == NVM_REQ_PENDING) {
                anyPending = TRUE;
            } else {
                anyFailed = TRUE;
                Dem_EventDirty[i] = TRUE;
                Dem_WriteMask &= ~bit;
            }
        }
    }
    if (anyPending == FALSE) {
        Dem_WritePending = FALSE;
        if ((anyFailed == TRUE) || (Dem_Block1Dirty == TRUE) ||
            (Dem_EventDirtyAny() == TRUE)) {
            Dem_Dirty = TRUE;
            if (anyFailed == TRUE) {
                Dem_WriteRetry = 10U;
            }
        } else {
            Dem_Dirty = FALSE;
        }
    }
}

void Dem_Init(void)
{
    uint8 i;
    Std_ReturnType result;

    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        Dem_ClearEvent(&Dem_Events[i]);
        Dem_EventTouched[i] = FALSE;
        Dem_EventDirty[i] = FALSE;
    }
    Dem_TimeStamp = 0U;
    Dem_Dirty = FALSE;
    Dem_Block1Dirty = FALSE;
    Dem_WritePending = FALSE;
    Dem_WriteMask = 0UL;
    Dem_WriteRetry = 0U;
    Dem_RestoreWait = 0U;

    /* NvM 块 1 为 8 字节异步读；事件块 9..24 保存完整事件记录。 */
    Dem_NvData.magic = 0UL;
    result = NvM_ReadBlock(DEM_NVM_BLOCK_ID, &Dem_NvData);
    Dem_RestorePending = (result == E_OK) ? TRUE : FALSE;

    /* 同步实现（含主机桩）已把数据复制到镜像中，可直接合并。 */
    if ((result == E_OK) && (Dem_NvData.magic == DEM_NVM_MAGIC)) {
        Dem_ApplyNvData();
        Dem_RestoreEventRecords();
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
    uint8 i;

    Dem_Initialized = FALSE;
    Dem_Dirty = FALSE;
    Dem_Block1Dirty = FALSE;
    Dem_WritePending = FALSE;
    Dem_WriteMask = 0UL;
    Dem_RestorePending = FALSE;
    for (i = 0U; i < DEM_NUM_EVENTS; ++i) {
        Dem_EventDirty[i] = FALSE;
    }
}

void Dem_MainFunction(void)
{
    if (Dem_Initialized == FALSE) {
        return;
    }

    ++Dem_TimeStamp;

    if (Dem_RestorePending == TRUE) {
        if (Dem_NvData.magic == DEM_NVM_MAGIC) {
            Dem_ApplyNvData();
            Dem_RestoreEventRecords();
            Dem_RestorePending = FALSE;
        } else {
            uint8 result = NVM_REQ_NOT_OK;

            if ((NvM_GetErrorStatus(DEM_NVM_BLOCK_ID, &result) == E_OK) &&
                (result != NVM_REQ_PENDING)) {
                if (Dem_NvData.magic == DEM_NVM_MAGIC) {
                    Dem_ApplyNvData();
                    Dem_RestoreEventRecords();
                }
                Dem_RestorePending = FALSE;
            } else if (result != NVM_REQ_PENDING) {
                ++Dem_RestoreWait;
                if (Dem_RestoreWait >= 100U) {
                    Dem_RestorePending = FALSE;
                }
            } else {
                /* 等待异步读完成。 */
            }
        }
    }

    if (Dem_RestoreActive() == TRUE) {
        return;
    }

    if (Dem_WritePending == TRUE) {
        Dem_CheckWriteCompletion();
    } else if (Dem_Dirty == TRUE) {
        if (Dem_WriteRetry > 0U) {
            --Dem_WriteRetry;
        } else {
            (void)Dem_StartWrite();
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
            Dem_EventTouched[i] = TRUE;
            Dem_EventDirty[i] = TRUE;
            FiM_EventStatusUpdate((Dem_EventIdType)i, Dem_Events[i].status);
        }
        found = TRUE;
    } else if (Dem_FindDtc(dtc, &index) == TRUE) {
        Dem_ClearEvent(&Dem_Events[index]);
        Dem_EventTouched[index] = TRUE;
        Dem_EventDirty[index] = TRUE;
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
    Dem_Block1Dirty = TRUE;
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
        uint8 oldAging = event->agingCounter;
        uint8 oldFailure = event->failureCount;
        boolean oldFreeze = event->freezeFrameValid;

        oldStatus = event->status;
        status = (uint8)(event->status &
                         (uint8)(~DEM_STATUS_TEST_FAILED_THIS_OPERATION_CYCLE));
        status |= DEM_STATUS_TEST_NOT_COMPLETED_THIS_OPERATION_CYCLE;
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
        if ((event->status != oldStatus) ||
            (event->agingCounter != oldAging) ||
            (event->failureCount != oldFailure) ||
            (event->freezeFrameValid != oldFreeze)) {
            Dem_Dirty = TRUE;
            Dem_Block1Dirty = TRUE;
            Dem_EventDirty[i] = TRUE;
            Dem_EventTouched[i] = TRUE;
        }
        if (event->status != oldStatus) {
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
