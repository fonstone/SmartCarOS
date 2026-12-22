/**
 * @file    Tm.h
 * @brief   SmartCarOs timer manager: static predefined timers over Gpt.
 */

#ifndef TM_H
#define TM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint32 Tm_TimeType;
typedef uint8 Tm_TimerType;

#define TM_TIMER_1US        ((Tm_TimerType)0U)
#define TM_TIMER_10US       ((Tm_TimerType)1U)
#define TM_TIMER_100US      ((Tm_TimerType)2U)
#define TM_TIMER_1MS        ((Tm_TimerType)3U)
#define TM_NUM_TIMERS       ((Tm_TimerType)4U)
#define TM_MAX_TIMER_NUM    TM_NUM_TIMERS

#define TM_TIMER_1US_MAX_US     ((uint32)1000000UL)
#define TM_TIMER_10US_MAX_US    ((uint32)10000000UL)
#define TM_TIMER_100US_MAX_US   ((uint32)100000000UL)
#define TM_TIMER_1MS_MAX_US     ((uint32)60000000UL)

typedef void (*Tm_CallbackType)(void);

typedef struct Tm_ConfigType_tag {
    uint8          gptChannel;
    uint32         maxValueUs;
    Tm_CallbackType pCallback;
    boolean        oneShot;
} Tm_ConfigType;

extern const Tm_ConfigType Tm_ConfigTable[TM_NUM_TIMERS];

void Tm_Init(void);
void Tm_MainFunction(void);
Std_ReturnType Tm_Start(uint8 TimerId, uint32 ValueUs);
void Tm_Stop(uint8 TimerId);
boolean Tm_IsExpired(uint8 TimerId);
Std_ReturnType Tm_SetCallback(uint8 TimerId, Tm_CallbackType pCallback);

Tm_TimeType Tm_GetTime(void);
Std_ReturnType Tm_GetTimeSpan(Tm_TimeType start, Tm_TimeType end,
                              Tm_TimeType *span);
void Tm_BusyWait(Tm_TimeType microseconds);
void Tm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL: free-running microsecond counter. */
Tm_TimeType Tm_Hal_GetCounterUs(void);

#ifdef __cplusplus
}
#endif

#endif /* TM_H */
