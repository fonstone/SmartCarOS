/**
 * @file    StbM.c
 * @brief   StbM implementation: local time-base advance, gateway sync,
 *          offset handling, timeout and state machine.
 */

#include "StbM.h"
#include "Det.h"

#define STBM_NUM_TIME_BASES         ((StbM_TimeBaseIdType)4U)
#define STBM_TIMEOUT_CYCLES         ((uint16)100U)
#define STBM_NANOS_PER_SECOND       ((uint32)1000000000UL)
#define STBM_NANOS_PER_MILLI        ((uint32)1000000UL)

typedef struct StbM_TimeBaseRuntimeType_tag {
    StbM_TimeBaseType base;
    StbM_TimeStampType offset;
    StbM_TimeBaseStateType state;
    uint16 cyclesSinceSync;
    boolean global;
} StbM_TimeBaseRuntimeType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static StbM_TimeBaseRuntimeType StbM_TimeBases[STBM_NUM_TIME_BASES];
static boolean StbM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define STBM_WEAK   __attribute__((weak))
#else
#define STBM_WEAK
#endif

STBM_WEAK uint32 StbM_Hal_GetElapsedNanoseconds(void)
{
    /* Host default: 1 ms per main-function cycle. */
    return STBM_NANOS_PER_MILLI;
}

static void StbM_Normalize(StbM_TimeStampType *time)
{
    if (time->nanoseconds >= STBM_NANOS_PER_SECOND) {
        time->seconds += (time->nanoseconds / STBM_NANOS_PER_SECOND);
        time->nanoseconds = (time->nanoseconds % STBM_NANOS_PER_SECOND);
    }
}

static void StbM_Add(StbM_TimeStampType *dst, const StbM_TimeStampType *src)
{
    dst->seconds += src->seconds;
    dst->nanoseconds += src->nanoseconds;
    StbM_Normalize(dst);
}

static void StbM_ComputeTime(const StbM_TimeBaseRuntimeType *base,
                             StbM_TimeType *out)
{
    out->seconds = base->base.time.seconds;
    out->nanoseconds = base->base.time.nanoseconds;
    StbM_Add((StbM_TimeStampType *)out,
             (const StbM_TimeStampType *)&base->offset);
    if (base->state == STBM_TIMEBASE_SYNCHRONIZED) {
        out->status = (StbM_TimeBaseStatusType)(
            base->base.status & (StbM_TimeBaseStatusType)~STBM_STATUS_TIMEOUT);
        out->status = (StbM_TimeBaseStatusType)(out->status |
                                                STBM_STATUS_SYNC_TO_GATEWAY);
    } else {
        out->status = (StbM_TimeBaseStatusType)(
            (base->base.status & (StbM_TimeBaseStatusType)
                                  ~STBM_STATUS_SYNC_TO_GATEWAY) |
            STBM_STATUS_SYNC_TO_LOCAL);
    }
}

void StbM_Init(void)
{
    StbM_TimeBaseIdType id;

    for (id = 0U; id < STBM_NUM_TIME_BASES; ++id) {
        StbM_TimeBases[id].base.time.seconds = 0U;
        StbM_TimeBases[id].base.time.nanoseconds = 0U;
        StbM_TimeBases[id].base.time.status = STBM_STATUS_SYNC_TO_LOCAL;
        StbM_TimeBases[id].base.status = STBM_STATUS_SYNC_TO_LOCAL;
        StbM_TimeBases[id].base.rateDeviation = 0;
        StbM_TimeBases[id].offset.seconds = 0U;
        StbM_TimeBases[id].offset.nanoseconds = 0U;
        StbM_TimeBases[id].offset.status = STBM_STATUS_OK;
        StbM_TimeBases[id].state = STBM_TIMEBASE_UNSYNCHRONIZED;
        StbM_TimeBases[id].cyclesSinceSync = 0U;
        StbM_TimeBases[id].global = FALSE;
    }
    StbM_Initialized = TRUE;
}

void StbM_MainFunction(void)
{
    StbM_TimeBaseIdType id;
    StbM_TimeStampType elapsed;

    if (StbM_Initialized == FALSE) {
        return;
    }

    elapsed.seconds = 0U;
    elapsed.nanoseconds = StbM_Hal_GetElapsedNanoseconds();
    elapsed.status = STBM_STATUS_OK;
    StbM_Normalize(&elapsed);

    for (id = 0U; id < STBM_NUM_TIME_BASES; ++id) {
        StbM_Add(&StbM_TimeBases[id].base.time, &elapsed);

        if (StbM_TimeBases[id].global == TRUE) {
            if (StbM_TimeBases[id].cyclesSinceSync < STBM_TIMEOUT_CYCLES) {
                ++StbM_TimeBases[id].cyclesSinceSync;
                if (StbM_TimeBases[id].state == STBM_TIMEBASE_SYNCHRONIZING) {
                    StbM_TimeBases[id].state =
                        STBM_TIMEBASE_SYNCHRONIZED;
                }
            } else {
                StbM_TimeBases[id].base.status = (StbM_TimeBaseStatusType)(
                    (StbM_TimeBases[id].base.status &
                     (StbM_TimeBaseStatusType)~STBM_STATUS_SYNC_TO_GATEWAY) |
                    STBM_STATUS_SYNC_TO_LOCAL | STBM_STATUS_TIMEOUT);
                StbM_TimeBases[id].state = STBM_TIMEBASE_UNSYNCHRONIZED;
                StbM_TimeBases[id].global = FALSE;
            }
        }
    }
}

Std_ReturnType StbM_GetTime(uint8 TimeBaseId, StbM_TimeType *pTime)
{
    if ((TimeBaseId >= (uint8)STBM_NUM_TIME_BASES) ||
        (StbM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (pTime == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    StbM_ComputeTime(&StbM_TimeBases[TimeBaseId], pTime);
    return E_OK;
}

Std_ReturnType StbM_GetCurrentTime(StbM_TimeBaseIdType timeBaseId,
                                   StbM_TimeStampType *time,
                                   StbM_TimeBaseStatusType *status)
{
    StbM_TimeType result;
    Std_ReturnType ret;

    ret = StbM_GetTime((uint8)timeBaseId, &result);
    if (ret != E_OK) {
        return ret;
    }
    if (time != NULL_PTR) {
        time->seconds = result.seconds;
        time->nanoseconds = result.nanoseconds;
        time->status = result.status;
    }
    if (status != NULL_PTR) {
        *status = result.status;
    }
    return E_OK;
}

Std_ReturnType StbM_SetGlobalTime(StbM_TimeBaseIdType timeBaseId,
                                  const StbM_TimeStampType *time)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) ||
        (StbM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (time == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    StbM_TimeBases[timeBaseId].base.time.seconds = time->seconds;
    StbM_TimeBases[timeBaseId].base.time.nanoseconds = time->nanoseconds;
    StbM_TimeBases[timeBaseId].base.time.status =
        (StbM_TimeBaseStatusType)(STBM_STATUS_SYNC_TO_GATEWAY |
                                  STBM_STATUS_GLOBAL_TIME_BASE);
    StbM_TimeBases[timeBaseId].base.status =
        (StbM_TimeBaseStatusType)(STBM_STATUS_SYNC_TO_GATEWAY |
                                  STBM_STATUS_GLOBAL_TIME_BASE);
    StbM_TimeBases[timeBaseId].offset.seconds = 0U;
    StbM_TimeBases[timeBaseId].offset.nanoseconds = 0U;
    StbM_TimeBases[timeBaseId].cyclesSinceSync = 0U;
    StbM_TimeBases[timeBaseId].global = TRUE;
    StbM_TimeBases[timeBaseId].state = STBM_TIMEBASE_SYNCHRONIZED;
    return E_OK;
}

Std_ReturnType StbM_UpdateTime(StbM_TimeBaseIdType timeBaseId,
                               const StbM_TimeStampType *time)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) ||
        (StbM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (time == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    StbM_TimeBases[timeBaseId].base.time.seconds = time->seconds;
    StbM_TimeBases[timeBaseId].base.time.nanoseconds = time->nanoseconds;
    StbM_TimeBases[timeBaseId].base.status =
        (StbM_TimeBaseStatusType)((StbM_TimeBases[timeBaseId].base.status &
                                   (StbM_TimeBaseStatusType)~STBM_STATUS_TIMEOUT) |
                                  STBM_STATUS_SYNC_TO_GATEWAY);
    StbM_TimeBases[timeBaseId].cyclesSinceSync = 0U;
    StbM_TimeBases[timeBaseId].global = TRUE;
    StbM_TimeBases[timeBaseId].state = STBM_TIMEBASE_SYNCHRONIZED;
    return E_OK;
}

Std_ReturnType StbM_SetOffset(StbM_TimeBaseIdType timeBaseId,
                              const StbM_TimeStampType *offset)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) ||
        (StbM_Initialized == FALSE) || (offset == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    StbM_TimeBases[timeBaseId].offset.seconds = offset->seconds;
    StbM_TimeBases[timeBaseId].offset.nanoseconds = offset->nanoseconds;
    StbM_TimeBases[timeBaseId].base.status |= STBM_STATUS_RATE_CORRECTION;
    return E_OK;
}

Std_ReturnType StbM_GetRateDeviation(StbM_TimeBaseIdType timeBaseId,
                                     sint16 *rateDeviation)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) ||
        (StbM_Initialized == FALSE) || (rateDeviation == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *rateDeviation = StbM_TimeBases[timeBaseId].base.rateDeviation;
    return E_OK;
}

Std_ReturnType StbM_SetRateDeviation(StbM_TimeBaseIdType timeBaseId,
                                     sint16 rateDeviation)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) ||
        (StbM_Initialized == FALSE)) {
        return E_NOT_OK;
    }
    StbM_TimeBases[timeBaseId].base.rateDeviation = rateDeviation;
    StbM_TimeBases[timeBaseId].base.status |= STBM_STATUS_RATE_CORRECTION;
    return E_OK;
}

StbM_TimeBaseStateType StbM_GetTimeBaseState(uint8 TimeBaseId)
{
    if ((TimeBaseId >= (uint8)STBM_NUM_TIME_BASES) ||
        (StbM_Initialized == FALSE)) {
        return STBM_TIMEBASE_UNINIT;
    }
    return StbM_TimeBases[TimeBaseId].state;
}

void StbM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_STBM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
