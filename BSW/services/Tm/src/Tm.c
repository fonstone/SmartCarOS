/**
 * @file    Tm.c
 * @brief   Tm 实现：基于 HAL 微秒计数器的预定义定时器。
 */

#include "Tm.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Tm_TimeType Tm_LastTimestamp;
static Tm_TimeType Tm_Timers[TM_NUM_TIMERS];
static boolean Tm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define TM_WEAK     __attribute__((weak))
#else
#define TM_WEAK
#endif

TM_WEAK Tm_TimeType Tm_Hal_GetCounterUs(void)
{
    /* 主机测试：以静态计数模拟 1us 递增；目标板必须以硬件计数器覆盖。 */
    static Tm_TimeType hostCounter;
    hostCounter += 10U;
    return hostCounter;
}

void Tm_Init(void)
{
    uint8 i;

    Tm_LastTimestamp = Tm_Hal_GetCounterUs();
    for (i = 0U; i < TM_NUM_TIMERS; ++i) {
        Tm_Timers[i] = 0U;
    }
    Tm_Initialized = TRUE;
}

void Tm_MainFunction(void)
{
    Tm_TimeType now;
    Tm_TimeType elapsed;

    if (Tm_Initialized == FALSE) {
        return;
    }

    now = Tm_Hal_GetCounterUs();
    elapsed = (now >= Tm_LastTimestamp) ? (Tm_TimeType)(now - Tm_LastTimestamp)
                                        : (Tm_TimeType)(0xFFFFFFFFUL - Tm_LastTimestamp + now + 1UL);
    Tm_LastTimestamp = now;

    Tm_Timers[TM_TIMER_1US] += elapsed;
    Tm_Timers[TM_TIMER_10US] += elapsed / 10U;
    Tm_Timers[TM_TIMER_100US] += elapsed / 100U;
}

Tm_TimeType Tm_GetTime(void)
{
    return Tm_Hal_GetCounterUs();
}

Std_ReturnType Tm_GetTimeSpan(Tm_TimeType start, Tm_TimeType end,
                              Tm_TimeType *span)
{
    if (span == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    *span = (end >= start) ? (Tm_TimeType)(end - start)
                           : (Tm_TimeType)(0xFFFFFFFFUL - start + end + 1UL);
    return E_OK;
}

void Tm_BusyWait(Tm_TimeType microseconds)
{
    Tm_TimeType start = Tm_Hal_GetCounterUs();
    Tm_TimeType elapsed = 0U;

    while (elapsed < microseconds) {
        Tm_TimeType now = Tm_Hal_GetCounterUs();
        elapsed = (now >= start) ? (Tm_TimeType)(now - start)
                                 : (Tm_TimeType)(0xFFFFFFFFUL - start + now + 1UL);
    }
}

void Tm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_TM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
