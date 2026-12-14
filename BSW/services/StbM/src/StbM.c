/**
 * @file    StbM.c
 * @brief   StbM 实现：4 个时基，本地推进 + 网关同步 + 超时检测。
 */

#include "StbM.h"
#include "Det.h"

#define STBM_NUM_TIME_BASES         ((StbM_TimeBaseIdType)4U)
#define STBM_TIMEOUT_CYCLES         ((uint16)100U)
#define STBM_NANOS_PER_SECOND       ((uint32)1000000000UL)
#define STBM_NANOS_PER_MILLI        ((uint32)1000000UL)

typedef struct StbM_TimeBaseStateType_tag {
    StbM_TimeBaseType base;
    StbM_TimeStampType offset;
    uint16 cyclesSinceSync;
    boolean global;
} StbM_TimeBaseStateType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static StbM_TimeBaseStateType StbM_TimeBases[STBM_NUM_TIME_BASES];
static boolean StbM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define STBM_WEAK   __attribute__((weak))
#else
#define STBM_WEAK
#endif

STBM_WEAK uint32 StbM_Hal_GetElapsedNanoseconds(void)
{
    /* 主机测试默认每周期 1ms；目标板以硬件计数器覆盖。 */
    return STBM_NANOS_PER_MILLI;
}

/**
 * @brief  时间戳归一化：纳秒进位到秒。
 */
static void StbM_Normalize(StbM_TimeStampType *time)
{
    while (time->nanoseconds >= STBM_NANOS_PER_SECOND) {
        time->nanoseconds -= STBM_NANOS_PER_SECOND;
        ++time->seconds;
    }
}

/**
 * @brief  时间戳相加。
 */
static void StbM_Add(StbM_TimeStampType *dst, const StbM_TimeStampType *src)
{
    dst->seconds += src->seconds;
    dst->nanoseconds += src->nanoseconds;
    StbM_Normalize(dst);
}

void StbM_Init(void)
{
    StbM_TimeBaseIdType id;

    for (id = 0U; id < STBM_NUM_TIME_BASES; ++id) {
        StbM_TimeBases[id].base.time.seconds = 0U;
        StbM_TimeBases[id].base.time.nanoseconds = 0U;
        StbM_TimeBases[id].base.status = STBM_STATUS_SYNC_TO_LOCAL;
        StbM_TimeBases[id].base.rateDeviation = 0;
        StbM_TimeBases[id].offset.seconds = 0U;
        StbM_TimeBases[id].offset.nanoseconds = 0U;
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
    StbM_Normalize(&elapsed);

    for (id = 0U; id < STBM_NUM_TIME_BASES; ++id) {
        StbM_Add(&StbM_TimeBases[id].base.time, &elapsed);
        StbM_Add(&StbM_TimeBases[id].base.time, &StbM_TimeBases[id].offset);

        if (StbM_TimeBases[id].global == TRUE) {
            if (StbM_TimeBases[id].cyclesSinceSync < STBM_TIMEOUT_CYCLES) {
                ++StbM_TimeBases[id].cyclesSinceSync;
            } else {
                StbM_TimeBases[id].base.status |= STBM_STATUS_TIMEOUT;
            }
        }
    }
}

Std_ReturnType StbM_GetCurrentTime(StbM_TimeBaseIdType timeBaseId,
                                   StbM_TimeStampType *time,
                                   StbM_TimeBaseStatusType *status)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) || (StbM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (time == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    *time = StbM_TimeBases[timeBaseId].base.time;
    if (status != NULL_PTR) {
        *status = StbM_TimeBases[timeBaseId].base.status;
    }
    return E_OK;
}

Std_ReturnType StbM_SetGlobalTime(StbM_TimeBaseIdType timeBaseId,
                                  const StbM_TimeStampType *time)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) || (StbM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (time == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    StbM_TimeBases[timeBaseId].base.time = *time;
    StbM_TimeBases[timeBaseId].base.status = (StbM_TimeBaseStatusType)(
        STBM_STATUS_SYNC_TO_GATEWAY | STBM_STATUS_GLOBAL_TIME_BASE);
    StbM_TimeBases[timeBaseId].cyclesSinceSync = 0U;
    StbM_TimeBases[timeBaseId].global = TRUE;
    return E_OK;
}

Std_ReturnType StbM_UpdateTime(StbM_TimeBaseIdType timeBaseId,
                               const StbM_TimeStampType *time)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) || (StbM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (time == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    StbM_TimeBases[timeBaseId].base.time = *time;
    StbM_TimeBases[timeBaseId].base.status &= (StbM_TimeBaseStatusType)~STBM_STATUS_TIMEOUT;
    StbM_TimeBases[timeBaseId].cyclesSinceSync = 0U;
    return E_OK;
}

Std_ReturnType StbM_SetOffset(StbM_TimeBaseIdType timeBaseId,
                              const StbM_TimeStampType *offset)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) || (offset == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_SET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    StbM_TimeBases[timeBaseId].offset = *offset;
    StbM_TimeBases[timeBaseId].base.status |= STBM_STATUS_RATE_CORRECTION;
    return E_OK;
}

Std_ReturnType StbM_GetRateDeviation(StbM_TimeBaseIdType timeBaseId,
                                     sint16 *rateDeviation)
{
    if ((timeBaseId >= STBM_NUM_TIME_BASES) || (rateDeviation == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *rateDeviation = StbM_TimeBases[timeBaseId].base.rateDeviation;
    return E_OK;
}

void StbM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_STBM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_STBM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
