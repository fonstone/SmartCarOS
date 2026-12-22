/**
 * @file    Gpt.c
 * @brief   Gpt 实现：软定时器 + 自由运行计数器。
 */

#include "Gpt.h"

#define GPT_NUM_CHANNELS    ((Gpt_ChannelType)4U)

typedef struct Gpt_ChannelStateType_tag {
    Gpt_ValueType start;
    Gpt_ValueType target;
    boolean running;
    boolean notification;
} Gpt_ChannelStateType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Gpt_ChannelStateType Gpt_Channels[GPT_NUM_CHANNELS];
static boolean Gpt_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define GPT_WEAK    __attribute__((weak))
#else
#define GPT_WEAK
#endif

GPT_WEAK Gpt_ValueType Gpt_Hal_GetFreeRunningCounter(void)
{
    /* 主机测试默认以 1 递增计数；目标板必须覆盖。 */
    static Gpt_ValueType hostCounter;
    ++hostCounter;
    return hostCounter;
}

void Gpt_Init(void)
{
    Gpt_ChannelType ch;

    for (ch = 0U; ch < GPT_NUM_CHANNELS; ++ch) {
        Gpt_Channels[ch].start = 0U;
        Gpt_Channels[ch].target = 0U;
        Gpt_Channels[ch].running = FALSE;
        Gpt_Channels[ch].notification = FALSE;
    }
    Gpt_Initialized = TRUE;
}

boolean Gpt_IsInitialized(void)
{
    return Gpt_Initialized;
}

void Gpt_DeInit(void)
{
    Gpt_ChannelType ch;

    for (ch = 0U; ch < GPT_NUM_CHANNELS; ++ch) {
        Gpt_Channels[ch].running = FALSE;
    }
    Gpt_Initialized = FALSE;
}

Gpt_ValueType Gpt_GetTimeElapsed(Gpt_ChannelType Channel)
{
    if ((Channel >= GPT_NUM_CHANNELS) || (Gpt_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_GPT, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return 0U;
    }
    if (Gpt_Channels[Channel].running == FALSE) {
        return 0U;
    }
    return (Gpt_ValueType)(Gpt_Hal_GetFreeRunningCounter() - Gpt_Channels[Channel].start);
}

Gpt_ValueType Gpt_GetTimeRemaining(Gpt_ChannelType Channel)
{
    Gpt_ValueType elapsed;
    Gpt_ValueType target;

    if ((Channel >= GPT_NUM_CHANNELS) || (Gpt_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_GPT, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return 0U;
    }
    if (Gpt_Channels[Channel].running == FALSE) {
        return 0U;
    }

    elapsed = Gpt_GetTimeElapsed(Channel);
    target = Gpt_Channels[Channel].target;
    return (elapsed >= target) ? 0U : (Gpt_ValueType)(target - elapsed);
}

void Gpt_StartTimer(Gpt_ChannelType Channel, Gpt_ValueType Value)
{
    if ((Channel >= GPT_NUM_CHANNELS) || (Gpt_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_GPT, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return;
    }
    Gpt_Channels[Channel].start = Gpt_Hal_GetFreeRunningCounter();
    Gpt_Channels[Channel].target = Value;
    Gpt_Channels[Channel].running = TRUE;
}

void Gpt_StopTimer(Gpt_ChannelType Channel)
{
    if ((Channel >= GPT_NUM_CHANNELS) || (Gpt_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_GPT, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return;
    }
    Gpt_Channels[Channel].running = FALSE;
}

Std_ReturnType Gpt_EnableNotification(Gpt_ChannelType Channel)
{
    if ((Channel >= GPT_NUM_CHANNELS) || (Gpt_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_GPT, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Gpt_Channels[Channel].notification = TRUE;
    return E_OK;
}

Std_ReturnType Gpt_DisableNotification(Gpt_ChannelType Channel)
{
    if ((Channel >= GPT_NUM_CHANNELS) || (Gpt_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_GPT, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Gpt_Channels[Channel].notification = FALSE;
    return E_OK;
}

void Gpt_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_GPT, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_GPT;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
