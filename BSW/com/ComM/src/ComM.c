/**
 * @file    ComM.c
 * @brief   ComM 实现：多请求方仲裁 + PNC 通道映射 + 总线状态机驱动。
 */

#include "ComM.h"
#include "CanSM.h"
#include "LinSM.h"
#include "EthSM.h"
#include "Det.h"

#define COMM_NM_REQUESTER       ((uint8)(COMM_MAX_REQUESTERS - 1U))

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static ComM_ModeType ComM_RequesterMode[COMM_NUM_CHANNELS][COMM_MAX_REQUESTERS];
static ComM_ModeType ComM_RequestedMode[COMM_NUM_CHANNELS];
static ComM_ModeType ComM_CurrentMode[COMM_NUM_CHANNELS];
static ComM_ModeType ComM_MaxMode[COMM_NUM_CHANNELS];
static ComM_InhibitionStatusType ComM_Inhibition[COMM_NUM_CHANNELS];
static uint8 ComM_PncChannelMask[COMM_NUM_PNCS];
static uint32 ComM_PncRequestedMask;
static uint32 ComM_PncNmMask;
static boolean ComM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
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

/**
 * @brief  判断通道是否被 PNC 唤醒。
 */
static boolean ComM_IsPncWakeChannel(uint8 channel)
{
    uint32 activeMask = ComM_PncRequestedMask | ComM_PncNmMask;
    uint8 pnc;
    uint8 bit = (uint8)(1U << channel);

    for (pnc = 0U; pnc < COMM_NUM_PNCS; ++pnc) {
        if (((activeMask & (1UL << pnc)) != 0UL) &&
            ((ComM_PncChannelMask[pnc] & bit) != 0U)) {
            return TRUE;
        }
    }
    return FALSE;
}

/**
 * @brief  重新仲裁通道有效请求模式。
 */
static void ComM_UpdateChannelRequest(uint8 channel)
{
    ComM_ModeType maxMode = COMM_NO_COMMUNICATION;
    uint8 requester;

    for (requester = 0U; requester < COMM_MAX_REQUESTERS; ++requester) {
        if (ComM_RequesterMode[channel][requester] > maxMode) {
            maxMode = ComM_RequesterMode[channel][requester];
        }
    }
    if (ComM_IsPncWakeChannel(channel) == TRUE) {
        maxMode = COMM_FULL_COMMUNICATION;
    }
    ComM_RequestedMode[channel] = maxMode;
}

void ComM_Init(void)
{
    uint8 ch;
    uint8 r;
    uint8 pnc;

    for (ch = 0U; ch < COMM_NUM_CHANNELS; ++ch) {
        for (r = 0U; r < COMM_MAX_REQUESTERS; ++r) {
            ComM_RequesterMode[ch][r] = COMM_NO_COMMUNICATION;
        }
        ComM_RequestedMode[ch] = COMM_NO_COMMUNICATION;
        ComM_CurrentMode[ch] = COMM_NO_COMMUNICATION;
        ComM_MaxMode[ch] = COMM_FULL_COMMUNICATION;
        ComM_Inhibition[ch] = COMM_INHIBITION_NONE;
    }
    for (pnc = 0U; pnc < COMM_NUM_PNCS; ++pnc) {
        ComM_PncChannelMask[pnc] =
            (uint8)(1U << (uint8)(pnc % COMM_NUM_CHANNELS));
    }
    ComM_PncRequestedMask = 0UL;
    ComM_PncNmMask = 0UL;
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

    ComM_RequesterMode[user][user] = mode;
    ComM_UpdateChannelRequest(user);
    return E_OK;
}

Std_ReturnType ComM_RequestComModeEx(uint8 channel, ComM_RequesterIdType requester,
                                     ComM_ModeType mode)
{
    if ((ComM_Initialized == FALSE) || (channel >= COMM_NUM_CHANNELS) ||
        (requester >= COMM_MAX_REQUESTERS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (mode > COMM_FULL_COMMUNICATION) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }
    ComM_RequesterMode[channel][requester] = mode;
    ComM_UpdateChannelRequest(channel);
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

Std_ReturnType ComM_GetChannelMode(uint8 channel, ComM_ModeType *mode)
{
    return ComM_GetCurrentMode((ComM_UserHandleType)channel, mode);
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

Std_ReturnType ComM_SetMaxComMode(uint8 channel, ComM_ModeType mode)
{
    if ((channel >= COMM_NUM_CHANNELS) || (mode > COMM_FULL_COMMUNICATION)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    ComM_MaxMode[channel] = mode;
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

Std_ReturnType ComM_SetInhibitionStatus(uint8 channel,
                                        ComM_InhibitionStatusType status)
{
    if (channel >= COMM_NUM_CHANNELS) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    ComM_Inhibition[channel] = status;
    return E_OK;
}

Std_ReturnType ComM_RequestPNC(uint8 pncId)
{
    if (pncId >= COMM_NUM_PNCS) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    ComM_PncRequestedMask |= (1UL << pncId);
    {
        uint8 ch;
        for (ch = 0U; ch < COMM_NUM_CHANNELS; ++ch) {
            ComM_UpdateChannelRequest(ch);
        }
    }
    return E_OK;
}

Std_ReturnType ComM_ReleasePNC(uint8 pncId)
{
    if (pncId >= COMM_NUM_PNCS) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    ComM_PncRequestedMask &= ~(1UL << pncId);
    {
        uint8 ch;
        for (ch = 0U; ch < COMM_NUM_CHANNELS; ++ch) {
            ComM_UpdateChannelRequest(ch);
        }
    }
    return E_OK;
}

boolean ComM_GetPNCStatus(uint8 pncId)
{
    uint32 activeMask;

    if (pncId >= COMM_NUM_PNCS) {
        return FALSE;
    }
    activeMask = ComM_PncRequestedMask | ComM_PncNmMask;
    return ((activeMask & (1UL << pncId)) != 0UL) ? TRUE : FALSE;
}

Std_ReturnType ComM_SetPncChannelMapping(uint8 pncId, uint8 channelMask)
{
    if (pncId >= COMM_NUM_PNCS) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    ComM_PncChannelMask[pncId] = channelMask;
    return E_OK;
}

Std_ReturnType ComM_GetPncChannelMask(uint8 pncId, uint8 *channelMask)
{
    if ((pncId >= COMM_NUM_PNCS) || (channelMask == NULL_PTR)) {
        return E_NOT_OK;
    }
    *channelMask = ComM_PncChannelMask[pncId];
    return E_OK;
}

void ComM_SetPncNmMask(uint32 pncVector)
{
    uint8 ch;

    ComM_PncNmMask = pncVector;
    for (ch = 0U; ch < COMM_NUM_CHANNELS; ++ch) {
        ComM_UpdateChannelRequest(ch);
    }
}

void ComM_BusSM_ModeIndication(uint8 channel, ComM_ModeType mode)
{
    if ((channel < COMM_NUM_CHANNELS) && (mode <= COMM_FULL_COMMUNICATION)) {
        ComM_CurrentMode[channel] = mode;
    }
}

void ComM_Nm_NetworkMode(uint8 channel)
{
    if (channel < COMM_NUM_CHANNELS) {
        ComM_RequesterMode[channel][COMM_NM_REQUESTER] =
            COMM_FULL_COMMUNICATION;
        ComM_UpdateChannelRequest(channel);
    }
}

void ComM_Nm_BusSleepMode(uint8 channel)
{
    if (channel < COMM_NUM_CHANNELS) {
        ComM_RequesterMode[channel][COMM_NM_REQUESTER] = COMM_NO_COMMUNICATION;
        ComM_UpdateChannelRequest(channel);
    }
}

void ComM_Nm_PrepareBusSleepMode(uint8 channel)
{
    if (channel < COMM_NUM_CHANNELS) {
        ComM_RequesterMode[channel][COMM_NM_REQUESTER] =
            COMM_SILENT_COMMUNICATION;
        ComM_UpdateChannelRequest(channel);
    }
}

void ComM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_COMM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
