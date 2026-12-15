/**
 * @file    SomeIpNm.c
 * @brief   SomeIpNm 实现：服务可用性 → ComM 通道唤醒/休眠联动。
 */

#include "SomeIpNm.h"
#include "SomeIp.h"
#include "Det.h"

typedef struct SomeIpNm_ServiceMapType_tag {
    boolean Valid;
    uint16  ServiceId;
    uint16  InstanceId;
    uint8   Channel;
    boolean Available;
} SomeIpNm_ServiceMapType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static SomeIpNm_ServiceMapType SomeIpNm_Services[SOMEIPNM_MAX_SERVICES];
static boolean SomeIpNm_UserRequest[COMM_NUM_CHANNELS];
static boolean SomeIpNm_ChannelActive[COMM_NUM_CHANNELS];
static SomeIpNm_StatisticsType SomeIpNm_Statistics;
static boolean SomeIpNm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#define SOMEIPNM_REQUESTER_ID   ((ComM_RequesterIdType)6U)

static void SomeIpNm_UpdateChannel(uint8 channel, boolean desired)
{
    if ((channel >= COMM_NUM_CHANNELS) ||
        (SomeIpNm_ChannelActive[channel] == desired)) {
        return;
    }
    if (desired == TRUE) {
        if (ComM_RequestComModeEx(channel, SOMEIPNM_REQUESTER_ID,
                                  COMM_FULL_COMMUNICATION) == E_OK) {
            SomeIpNm_ChannelActive[channel] = TRUE;
            ++SomeIpNm_Statistics.WakeCount;
        }
    } else {
        if (ComM_RequestComModeEx(channel, SOMEIPNM_REQUESTER_ID,
                                  COMM_NO_COMMUNICATION) == E_OK) {
            SomeIpNm_ChannelActive[channel] = FALSE;
            ++SomeIpNm_Statistics.SleepCount;
        }
    }
}

Std_ReturnType SomeIpNm_Init(void)
{
    uint8 i;

    for (i = 0U; i < SOMEIPNM_MAX_SERVICES; ++i) {
        SomeIpNm_Services[i].Valid = FALSE;
        SomeIpNm_Services[i].ServiceId = 0U;
        SomeIpNm_Services[i].InstanceId = 1U;
        SomeIpNm_Services[i].Channel = 0U;
        SomeIpNm_Services[i].Available = FALSE;
    }
    for (i = 0U; i < COMM_NUM_CHANNELS; ++i) {
        SomeIpNm_UserRequest[i] = FALSE;
        SomeIpNm_ChannelActive[i] = FALSE;
    }
    SomeIpNm_Statistics.WakeCount = 0UL;
    SomeIpNm_Statistics.SleepCount = 0UL;
    SomeIpNm_Statistics.ServiceOnline = 0UL;
    SomeIpNm_Statistics.ServiceOffline = 0UL;
    SomeIpNm_Initialized = TRUE;
    return E_OK;
}

void SomeIpNm_MainFunction(void)
{
    uint8 i;
    boolean desired[COMM_NUM_CHANNELS];
    uint8 ch;
    boolean available;

    if (SomeIpNm_Initialized == FALSE) {
        return;
    }
    for (ch = 0U; ch < COMM_NUM_CHANNELS; ++ch) {
        desired[ch] = SomeIpNm_UserRequest[ch];
    }
    for (i = 0U; i < SOMEIPNM_MAX_SERVICES; ++i) {
        if (SomeIpNm_Services[i].Valid == FALSE) {
            continue;
        }
        available = FALSE;
        (void)SomeIpSd_IsServiceAvailable(SomeIpNm_Services[i].ServiceId,
                                          SomeIpNm_Services[i].InstanceId,
                                          &available);
        if (available != SomeIpNm_Services[i].Available) {
            SomeIpNm_Services[i].Available = available;
            if (available == TRUE) {
                ++SomeIpNm_Statistics.ServiceOnline;
            } else {
                ++SomeIpNm_Statistics.ServiceOffline;
            }
        }
        if ((available == TRUE) &&
            (SomeIpNm_Services[i].Channel < COMM_NUM_CHANNELS)) {
            desired[SomeIpNm_Services[i].Channel] = TRUE;
        }
    }
    for (ch = 0U; ch < COMM_NUM_CHANNELS; ++ch) {
        SomeIpNm_UpdateChannel(ch, desired[ch]);
    }
}

Std_ReturnType SomeIpNm_RegisterServiceInstance(uint16 serviceId,
                                                uint16 instanceId,
                                                uint8 channel)
{
    uint8 i;
    SomeIpNm_ServiceMapType *slot = NULL_PTR;

    if ((SomeIpNm_Initialized == FALSE) || (channel >= COMM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIPNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    for (i = 0U; i < SOMEIPNM_MAX_SERVICES; ++i) {
        if ((SomeIpNm_Services[i].Valid == TRUE) &&
            (SomeIpNm_Services[i].ServiceId == serviceId) &&
            (SomeIpNm_Services[i].InstanceId == instanceId)) {
            slot = &SomeIpNm_Services[i];
            break;
        }
        if ((SomeIpNm_Services[i].Valid == FALSE) && (slot == NULL_PTR)) {
            slot = &SomeIpNm_Services[i];
        }
    }
    if (slot == NULL_PTR) {
        return E_NOT_OK;
    }
    slot->Valid = TRUE;
    slot->ServiceId = serviceId;
    slot->InstanceId = instanceId;
    slot->Channel = channel;
    slot->Available = FALSE;
    return E_OK;
}

Std_ReturnType SomeIpNm_RegisterService(uint16 serviceId, uint8 channel)
{
    return SomeIpNm_RegisterServiceInstance(serviceId, 1U, channel);
}

Std_ReturnType SomeIpNm_NetworkRequest(uint8 channel)
{
    if ((SomeIpNm_Initialized == FALSE) || (channel >= COMM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIPNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    SomeIpNm_UserRequest[channel] = TRUE;
    SomeIpNm_UpdateChannel(channel, TRUE);
    return E_OK;
}

Std_ReturnType SomeIpNm_NetworkRelease(uint8 channel)
{
    if ((SomeIpNm_Initialized == FALSE) || (channel >= COMM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIPNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    SomeIpNm_UserRequest[channel] = FALSE;
    return E_OK;
}

Std_ReturnType SomeIpNm_GetChannelActive(uint8 channel, boolean *active)
{
    if ((channel >= COMM_NUM_CHANNELS) || (active == NULL_PTR)) {
        return E_NOT_OK;
    }
    *active = SomeIpNm_ChannelActive[channel];
    return E_OK;
}

Std_ReturnType SomeIpNm_GetStatistics(SomeIpNm_StatisticsType *stats)
{
    if (stats == NULL_PTR) {
        return E_NOT_OK;
    }
    *stats = SomeIpNm_Statistics;
    return E_OK;
}

void SomeIpNm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIPNM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_SOMEIPNM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
