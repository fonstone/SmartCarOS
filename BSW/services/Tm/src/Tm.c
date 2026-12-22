/**
 * @file    Tm.c
 * @brief   Tm implementation: predefined timers, expiry callbacks and Gpt
 *          driver hooks.
 */

#include "Tm.h"
#include "Det.h"
#include "Gpt.h"

typedef struct Tm_TimerRuntimeType_tag {
    Tm_TimeType startUs;
    Tm_TimeType valueUs;
    Tm_CallbackType callback;
    boolean running;
    boolean expired;
    boolean periodic;
} Tm_TimerRuntimeType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Tm_TimeType Tm_LastTimestamp;
static Tm_TimeType Tm_Timers[TM_NUM_TIMERS];
static Tm_TimerRuntimeType Tm_Runtime[TM_NUM_TIMERS];
static boolean Tm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define TM_WEAK     __attribute__((weak))
#else
#define TM_WEAK
#endif

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

TM_WEAK const Tm_ConfigType Tm_ConfigTable[TM_NUM_TIMERS] = {
    { 0U, TM_TIMER_1US_MAX_US, NULL_PTR, TRUE },
    { 1U, TM_TIMER_10US_MAX_US, NULL_PTR, TRUE },
    { 2U, TM_TIMER_100US_MAX_US, NULL_PTR, TRUE },
    { 3U, TM_TIMER_1MS_MAX_US, NULL_PTR, TRUE }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

TM_WEAK Tm_TimeType Tm_Hal_GetCounterUs(void)
{
    /* Host test default: increments by 10 us on each call. */
    static Tm_TimeType hostCounter;
    hostCounter += 10U;
    return hostCounter;
}

static Tm_TimeType Tm_Elapsed(Tm_TimeType start, Tm_TimeType now)
{
    return (now >= start) ? (Tm_TimeType)(now - start)
                          : (Tm_TimeType)(0xFFFFFFFFUL - start + now + 1UL);
}

void Tm_Init(void)
{
    uint8 i;

    Tm_LastTimestamp = Tm_Hal_GetCounterUs();
    for (i = 0U; i < TM_NUM_TIMERS; ++i) {
        Tm_Timers[i] = 0U;
        Tm_Runtime[i].startUs = 0U;
        Tm_Runtime[i].valueUs = 0U;
        Tm_Runtime[i].callback = Tm_ConfigTable[i].pCallback;
        Tm_Runtime[i].running = FALSE;
        Tm_Runtime[i].expired = FALSE;
        Tm_Runtime[i].periodic = (Tm_ConfigTable[i].oneShot == TRUE)
                                     ? FALSE : TRUE;
    }
    Tm_Initialized = TRUE;
}

void Tm_MainFunction(void)
{
    Tm_TimeType now;
    Tm_TimeType elapsed;
    uint8 i;

    if (Tm_Initialized == FALSE) {
        return;
    }

    now = Tm_Hal_GetCounterUs();
    elapsed = Tm_Elapsed(Tm_LastTimestamp, now);
    Tm_LastTimestamp = now;
    Tm_Timers[TM_TIMER_1US] += elapsed;
    Tm_Timers[TM_TIMER_10US] += (elapsed / 10U);
    Tm_Timers[TM_TIMER_100US] += (elapsed / 100U);

    for (i = 0U; i < TM_NUM_TIMERS; ++i) {
        Tm_TimerRuntimeType *timer = &Tm_Runtime[i];

        if (timer->running == FALSE) {
            continue;
        }
        if ((timer->periodic == TRUE) && (timer->expired == TRUE)) {
            timer->expired = FALSE;
        }
        if (timer->expired == TRUE) {
            continue;
        }
        if (Tm_Elapsed(timer->startUs, now) >= timer->valueUs) {
            timer->expired = TRUE;
            if (timer->callback != NULL_PTR) {
                timer->callback();
            }
            if (timer->periodic == TRUE) {
                timer->startUs = now;
                timer->expired = FALSE;
            } else {
                timer->running = FALSE;
                if (Gpt_IsInitialized() == TRUE) {
                    Gpt_StopTimer(Tm_ConfigTable[i].gptChannel);
                }
            }
        }
    }
}

Std_ReturnType Tm_Start(uint8 TimerId, uint32 ValueUs)
{
    const Tm_ConfigType *pCfg;
    Tm_TimerRuntimeType *timer;

    if ((TimerId >= (uint8)TM_NUM_TIMERS) ||
        (Tm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    pCfg = &Tm_ConfigTable[TimerId];
    if (ValueUs > pCfg->maxValueUs) {
        BSW_DET_REPORT(BSW_MODULE_ID_TM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    timer = &Tm_Runtime[TimerId];
    timer->startUs = Tm_Hal_GetCounterUs();
    timer->valueUs = ValueUs;
    timer->periodic = (pCfg->oneShot == TRUE) ? FALSE : TRUE;
    timer->running = TRUE;
    timer->expired = FALSE;
    if (timer->callback == NULL_PTR) {
        timer->callback = pCfg->pCallback;
    }
    if (Gpt_IsInitialized() == TRUE) {
        Gpt_StartTimer((Gpt_ChannelType)pCfg->gptChannel, ValueUs);
    }
    return E_OK;
}

void Tm_Stop(uint8 TimerId)
{
    if ((TimerId >= (uint8)TM_NUM_TIMERS) ||
        (Tm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return;
    }
    Tm_Runtime[TimerId].running = FALSE;
    Tm_Runtime[TimerId].expired = FALSE;
    if (Gpt_IsInitialized() == TRUE) {
        Gpt_StopTimer((Gpt_ChannelType)Tm_ConfigTable[TimerId].gptChannel);
    }
}

boolean Tm_IsExpired(uint8 TimerId)
{
    if ((TimerId >= (uint8)TM_NUM_TIMERS) ||
        (Tm_Initialized == FALSE)) {
        return FALSE;
    }
    return Tm_Runtime[TimerId].expired;
}

Std_ReturnType Tm_SetCallback(uint8 TimerId, Tm_CallbackType pCallback)
{
    if ((TimerId >= (uint8)TM_NUM_TIMERS) ||
        (Tm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_TM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (pCallback == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TM, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    Tm_Runtime[TimerId].callback = pCallback;
    return E_OK;
}

Tm_TimeType Tm_GetTime(void)
{
    return Tm_Hal_GetCounterUs();
}

Std_ReturnType Tm_GetTimeSpan(Tm_TimeType start, Tm_TimeType end,
                              Tm_TimeType *span)
{
    if (span == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *span = Tm_Elapsed(start, end);
    return E_OK;
}

void Tm_BusyWait(Tm_TimeType microseconds)
{
    Tm_TimeType start = Tm_Hal_GetCounterUs();
    Tm_TimeType elapsed = 0U;

    while (elapsed < microseconds) {
        Tm_TimeType now = Tm_Hal_GetCounterUs();
        elapsed = Tm_Elapsed(start, now);
    }
}

void Tm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_TM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_TM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
