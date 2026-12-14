/**
 * @file    ComM.c
 * @brief   ComM 实现：模式仲裁表 + 总线状态机驱动 + PNC。
 */

#include "ComM.h"
#include "CanSM.h"
#include "LinSM.h"
#include "EthSM.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static ComM_ModeType ComM_RequestedMode[COMM_NUM_CHANNELS];
static ComM_ModeType ComM_CurrentMode[COMM_NUM_CHANNELS];
static ComM_ModeType ComM_MaxMode[COMM_NUM_CHANNELS];
static ComM_InhibitionStatusType ComM_Inhibition[COMM_NUM_CHANNELS];
static uint32 ComM_PncRequestedMask;
static boolean ComM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/**
 * @brief  驱动对应总线的状态机。
 */
static void ComM_DriveBus(uint8 channel, ComM_ModeType mode)
{
    switch (channel) {
    case 0U:
    case 1U:
        (void)CanSM_RequestComMode(channel, mode);
        break;
    case 2U:
        (void)LinSM_RequestComMode(channel, mode);
        break;
    case 3U:
        (void)EthSM_RequestComMode(channel, mode);
        break;
    default:
        break;
    }
}

void ComM_Init(void)
{
    uint8 ch;

    for (ch = 0U; ch < COMM_NUM_CHANNELS; ++ch) {
        ComM_RequestedMode[ch] = COMM_NO_COMMUNICATION;
        ComM_CurrentMode[ch] = COMM_NO_COMMUNICATION;
        ComM_MaxMode[ch] = COMM_FULL_COMMUNICATION;
        ComM_Inhibition[ch] = COMM_INHIBITION_NONE;
    }
    ComM_PncRequestedMask = 0UL;
    ComM_Initialized = TRUE;
}

void ComM_DeInit(void)
{
    ComM_Initialized = FALSE;
}

void ComM_MainFunction(void)
{
    uint8 ch;
    ComM_ModeType target;

    if (ComM_Initialized == FALSE) {
        return;
    }

    for (ch = 0U; ch < COMM_NUM_CHANNELS; ++ch) {
        target = ComM_RequestedMode[ch];
        if (target > ComM_MaxMode[ch]) {
            target = ComM_MaxMode[ch];
        }
        if (ComM_Inhibition[ch] == COMM_INHIBITION_REQUEST) {
            target = COMM_NO_COMMUNICATION;
        }

        if (target != ComM_CurrentMode[ch]) {
            ComM_DriveBus(ch, target);
            ComM_CurrentMode[ch] = target;
        }
    }
}

Std_ReturnType ComM_RequestComMode(ComM_UserHandleType user, ComM_ModeType mode)
{
    if ((user >= COMM_NUM_CHANNELS) || (ComM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (mode > COMM_FULL_COMMUNICATION) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }

    if (mode > ComM_RequestedMode[user]) {
        ComM_RequestedMode[user] = mode;
    }
    return E_OK;
}

Std_ReturnType ComM_GetRequestedMode(ComM_UserHandleType user,
                                     ComM_ModeType *mode)
{
    if ((user >= COMM_NUM_CHANNELS) || (mode == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *mode = ComM_RequestedMode[user];
    return E_OK;
}

Std_ReturnType ComM_GetCurrentMode(ComM_UserHandleType user,
                                   ComM_ModeType *mode)
{
    if ((user >= COMM_NUM_CHANNELS) || (mode == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *mode = ComM_CurrentMode[user];
    return E_OK;
}

Std_ReturnType ComM_GetMaxComMode(ComM_UserHandleType user,
                                  ComM_ModeType *mode)
{
    if ((user >= COMM_NUM_CHANNELS) || (mode == NULL_PTR)) {
        return E_NOT_OK;
    }
    *mode = ComM_MaxMode[user];
    return E_OK;
}

Std_ReturnType ComM_GetInhibitionStatus(ComM_UserHandleType user,
                                        ComM_InhibitionStatusType *status)
{
    if ((user >= COMM_NUM_CHANNELS) || (status == NULL_PTR)) {
        return E_NOT_OK;
    }
    *status = ComM_Inhibition[user];
    return E_OK;
}

Std_ReturnType ComM_RequestPNC(uint8 pncId)
{
    if (pncId >= COMM_NUM_PNCS) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    ComM_PncRequestedMask |= (1UL << pncId);
    return E_OK;
}

Std_ReturnType ComM_ReleasePNC(uint8 pncId)
{
    if (pncId >= COMM_NUM_PNCS) {
        return E_NOT_OK;
    }
    ComM_PncRequestedMask &= ~(1UL << pncId);
    return E_OK;
}

boolean ComM_GetPNCStatus(uint8 pncId)
{
    if (pncId >= COMM_NUM_PNCS) {
        return FALSE;
    }
    return ((ComM_PncRequestedMask & (1UL << pncId)) != 0UL) ? TRUE : FALSE;
}

void ComM_BusSM_ModeIndication(uint8 channel, ComM_ModeType mode)
{
    if (channel < COMM_NUM_CHANNELS) {
        ComM_CurrentMode[channel] = mode;
    }
}

void ComM_Nm_NetworkMode(uint8 channel)
{
    if (channel < COMM_NUM_CHANNELS) {
        ComM_RequestedMode[channel] = COMM_FULL_COMMUNICATION;
    }
}

void ComM_Nm_BusSleepMode(uint8 channel)
{
    if (channel < COMM_NUM_CHANNELS) {
        ComM_RequestedMode[channel] = COMM_NO_COMMUNICATION;
    }
}

void ComM_Nm_PrepareBusSleepMode(uint8 channel)
{
    if (channel < COMM_NUM_CHANNELS) {
        ComM_RequestedMode[channel] = COMM_SILENT_COMMUNICATION;
    }
}

void ComM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_COMM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
