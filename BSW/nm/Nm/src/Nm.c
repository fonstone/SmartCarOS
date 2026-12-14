/**
 * @file    Nm.c
 * @brief   Nm 实现：独立 NM 状态机（超时 → 准备休眠 → 总线休眠）。
 */

#include "Nm.h"
#include "Det.h"

#define NM_TIMEOUT_TIME             ((uint16)200U)   /* 2000ms / 10ms */
#define NM_WAIT_BUS_SLEEP_TIME      ((uint16)150U)   /* 1500ms */

typedef struct Nm_ChannelType_tag {
    Nm_StateType state;
    uint16       timeoutTimer;
    uint16       sleepTimer;
    boolean      networkRequested;
} Nm_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Nm_ChannelType Nm_Channels[NM_NUM_CHANNELS];
static boolean Nm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

void Nm_Init(void)
{
    uint8 ch;

    for (ch = 0U; ch < NM_NUM_CHANNELS; ++ch) {
        Nm_Channels[ch].state = NM_STATE_BUS_SLEEP;
        Nm_Channels[ch].timeoutTimer = 0U;
        Nm_Channels[ch].sleepTimer = 0U;
        Nm_Channels[ch].networkRequested = FALSE;
    }
    Nm_Initialized = TRUE;
}

void Nm_MainFunction(void)
{
    uint8 ch;

    if (Nm_Initialized == FALSE) {
        return;
    }

    for (ch = 0U; ch < NM_NUM_CHANNELS; ++ch) {
        Nm_ChannelType *nm = &Nm_Channels[ch];

        switch (nm->state) {
        case NM_STATE_BUS_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = NM_STATE_NORMAL;
                nm->timeoutTimer = 0U;
            }
            break;

        case NM_STATE_NORMAL:
            if (nm->networkRequested == TRUE) {
                nm->timeoutTimer = 0U;
            } else if (++nm->timeoutTimer >= NM_TIMEOUT_TIME) {
                nm->state = NM_STATE_READY_SLEEP;
                nm->sleepTimer = 0U;
            } else {
                /* 保持 NORMAL。 */
            }
            break;

        case NM_STATE_READY_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = NM_STATE_NORMAL;
                nm->timeoutTimer = 0U;
            } else if (++nm->sleepTimer >= NM_WAIT_BUS_SLEEP_TIME) {
                nm->state = NM_STATE_PREPARE_BUS_SLEEP;
            } else {
                /* 保持 READY_SLEEP。 */
            }
            break;

        case NM_STATE_PREPARE_BUS_SLEEP:
            nm->state = NM_STATE_BUS_SLEEP;
            nm->timeoutTimer = 0U;
            nm->sleepTimer = 0U;
            break;

        default:
            nm->state = NM_STATE_BUS_SLEEP;
            break;
        }
    }
}

Std_ReturnType Nm_NetworkRequest(uint8 channel)
{
    if ((Nm_Initialized == FALSE) || (channel >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    Nm_Channels[channel].networkRequested = TRUE;
    return E_OK;
}

Std_ReturnType Nm_NetworkRelease(uint8 channel)
{
    if ((Nm_Initialized == FALSE) || (channel >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    Nm_Channels[channel].networkRequested = FALSE;
    return E_OK;
}

uint8 Nm_GetState(uint8 channel)
{
    if ((Nm_Initialized == FALSE) || (channel >= NM_NUM_CHANNELS)) {
        return NM_STATE_BUS_SLEEP;
    }
    return Nm_Channels[channel].state;
}

void Nm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_NM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
