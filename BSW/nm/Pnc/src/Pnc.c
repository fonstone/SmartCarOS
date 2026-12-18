/**
 * @file    Pnc.c
 * @brief   PNC 实现：三态状态机 + 通道映射 + PN 向量计算/解析 + ComM 联动。
 */

#include "Pnc.h"
#include "ComM.h"
#include "Det.h"

typedef struct Pnc_ControlType_tag {
    boolean       Valid;
    Pnc_StateType State;
    boolean       LocalRequest;
    boolean       RemoteRequest;
    uint16        PrepareTimer;
    uint16        RemoteTimer;
    uint8         ChannelMask;
    uint8         BitPos;
    uint32        ActiveCycles;
} Pnc_ControlType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Pnc_ControlType Pnc_Controls[PNC_MAX_NUM];
static Pnc_StatisticsType Pnc_Statistics;
static uint16 Pnc_PrepareSleepCycles;
static uint16 Pnc_RemoteTimeoutCycles;
static boolean Pnc_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static boolean Pnc_ValidId(uint16 pncId)
{
    return ((Pnc_Initialized == TRUE) && (pncId < PNC_MAX_NUM)) ? TRUE : FALSE;
}

/**
 * @brief  进入 ACTIVE 状态并记录统计。
 */
static void Pnc_Activate(Pnc_ControlType *ctrl)
{
    if (ctrl->State != PNC_STATE_ACTIVE) {
        ctrl->State = PNC_STATE_ACTIVE;
        ctrl->PrepareTimer = 0U;
        ++Pnc_Statistics.Activations;
    }
}

Std_ReturnType Pnc_Init(void)
{
    uint16 i;

    for (i = 0U; i < PNC_MAX_NUM; ++i) {
        boolean hadRequest =
            ((Pnc_Controls[i].LocalRequest == TRUE) ||
             (Pnc_Controls[i].RemoteRequest == TRUE) ||
             (Pnc_Controls[i].State != PNC_STATE_INACTIVE)) ? TRUE : FALSE;
        uint8 existingMask = 0U;
        uint8 defaultMask = (uint8)(1U << (uint8)(i % PNC_CHANNEL_NUM));

        if ((hadRequest == TRUE) && (i < (uint16)COMM_NUM_PNCS)) {
            (void)ComM_ReleasePNC((uint8)i);
        }
        Pnc_Controls[i].Valid = TRUE;
        Pnc_Controls[i].State = PNC_STATE_INACTIVE;
        Pnc_Controls[i].LocalRequest = FALSE;
        Pnc_Controls[i].RemoteRequest = FALSE;
        Pnc_Controls[i].PrepareTimer = 0U;
        Pnc_Controls[i].RemoteTimer = 0U;
        if ((i < (uint16)COMM_NUM_PNCS) &&
            (ComM_GetPncChannelMask((uint8)i, &existingMask) == E_OK) &&
            ((existingMask & 0x0FU) != 0U)) {
            Pnc_Controls[i].ChannelMask = (uint8)(existingMask & 0x0FU);
        } else {
            Pnc_Controls[i].ChannelMask = defaultMask;
            if (i < (uint16)COMM_NUM_PNCS) {
                (void)ComM_SetPncChannelMapping((uint8)i, defaultMask);
            }
        }
        Pnc_Controls[i].BitPos = (uint8)i;
        Pnc_Controls[i].ActiveCycles = 0UL;
    }
    Pnc_Statistics.RequestCount = 0UL;
    Pnc_Statistics.ReleaseCount = 0UL;
    Pnc_Statistics.Activations = 0UL;
    Pnc_Statistics.Sleeps = 0UL;
    Pnc_Statistics.RemoteWakeups = 0UL;
    Pnc_Statistics.ActiveCycles = 0UL;
    Pnc_PrepareSleepCycles = PNC_PREPARE_SLEEP_CYCLES;
    Pnc_RemoteTimeoutCycles = PNC_REMOTE_TIMEOUT_CYCLES;
    Pnc_Initialized = TRUE;
    return E_OK;
}

boolean Pnc_IsInitialized(void)
{
    return Pnc_Initialized;
}

Std_ReturnType Pnc_Request(uint16 pncId)
{
    Pnc_ControlType *ctrl;

    if (Pnc_ValidId(pncId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    ctrl = &Pnc_Controls[pncId];
    ctrl->LocalRequest = TRUE;
    Pnc_Activate(ctrl);
    ++Pnc_Statistics.RequestCount;
    if (pncId < (uint16)COMM_NUM_PNCS) {
        (void)ComM_RequestPNC((uint8)pncId);
    }
    return E_OK;
}

Std_ReturnType Pnc_Release(uint16 pncId)
{
    Pnc_ControlType *ctrl;

    if (Pnc_ValidId(pncId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    ctrl = &Pnc_Controls[pncId];
    ctrl->LocalRequest = FALSE;
    ++Pnc_Statistics.ReleaseCount;
    if ((ctrl->State == PNC_STATE_ACTIVE) &&
        (ctrl->RemoteRequest == FALSE)) {
        ctrl->State = PNC_STATE_PREPARE_SLEEP;
        ctrl->PrepareTimer = 0U;
    }
    return E_OK;
}

Pnc_StateType Pnc_GetState(uint16 pncId)
{
    if ((Pnc_Initialized == FALSE) || (pncId >= PNC_MAX_NUM)) {
        return PNC_STATE_INACTIVE;
    }
    return Pnc_Controls[pncId].State;
}

void Pnc_MainFunction(void)
{
    uint16 i;

    if (Pnc_Initialized == FALSE) {
        return;
    }
    for (i = 0U; i < PNC_MAX_NUM; ++i) {
        Pnc_ControlType *ctrl = &Pnc_Controls[i];

        if (ctrl->RemoteRequest == TRUE) {
            if (ctrl->RemoteTimer > 0U) {
                --ctrl->RemoteTimer;
            }
            if (ctrl->RemoteTimer == 0U) {
                ctrl->RemoteRequest = FALSE;
            }
        }

        switch (ctrl->State) {
        case PNC_STATE_INACTIVE:
            break;

        case PNC_STATE_ACTIVE:
            ++Pnc_Statistics.ActiveCycles;
            ctrl->ActiveCycles++;
            if ((ctrl->LocalRequest == FALSE) &&
                (ctrl->RemoteRequest == FALSE)) {
                ctrl->State = PNC_STATE_PREPARE_SLEEP;
                ctrl->PrepareTimer = 0U;
            } else if (i < (uint16)COMM_NUM_PNCS) {
                (void)ComM_RequestPNC((uint8)i);
            } else {
                /* 超出 ComM PNC 范围时不联动 ComM。 */
            }
            break;

        case PNC_STATE_PREPARE_SLEEP:
            if ((ctrl->LocalRequest == TRUE) ||
                (ctrl->RemoteRequest == TRUE)) {
                Pnc_Activate(ctrl);
                if (i < (uint16)COMM_NUM_PNCS) {
                    (void)ComM_RequestPNC((uint8)i);
                }
            } else {
                ++ctrl->PrepareTimer;
                if (ctrl->PrepareTimer >= Pnc_PrepareSleepCycles) {
                    ctrl->State = PNC_STATE_INACTIVE;
                    ctrl->PrepareTimer = 0U;
                    ++Pnc_Statistics.Sleeps;
                    if (i < (uint16)COMM_NUM_PNCS) {
                        (void)ComM_ReleasePNC((uint8)i);
                    }
                }
            }
            break;

        default:
            ctrl->State = PNC_STATE_INACTIVE;
            break;
        }
    }
}

Std_ReturnType Pnc_SetChannelMapping(uint16 pncId, uint8 channelMask,
                                     uint8 bitPos)
{
    if ((Pnc_Initialized == FALSE) || (pncId >= PNC_MAX_NUM) ||
        ((channelMask & 0xF0U) != 0U) || ((channelMask & 0x0FU) == 0U) ||
        (bitPos >= (uint8)(PNC_PN_VECTOR_BYTES * 8U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_SET_MODE,
                       (Pnc_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                  : BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    Pnc_Controls[pncId].ChannelMask = channelMask;
    Pnc_Controls[pncId].BitPos = bitPos;
    if (pncId < (uint16)COMM_NUM_PNCS) {
        (void)ComM_SetPncChannelMapping((uint8)pncId, channelMask);
    }
    return E_OK;
}

Std_ReturnType Pnc_GetMappedChannels(uint16 pncId, uint8 *channelMask,
                                     uint8 *bitPos)
{
    if ((Pnc_Initialized == FALSE) || (pncId >= PNC_MAX_NUM) ||
        (channelMask == NULL_PTR) || (bitPos == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_GET_MODE,
                       (Pnc_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                  : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *channelMask = Pnc_Controls[pncId].ChannelMask;
    *bitPos = Pnc_Controls[pncId].BitPos;
    return E_OK;
}

void Pnc_CalcTxPnVector(uint8 ChannelIdx, uint8 *pPnVector)
{
    uint16 i;

    if ((pPnVector == NULL_PTR) || (ChannelIdx >= PNC_CHANNEL_NUM)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (Pnc_Initialized == FALSE) {
        for (i = 0U; i < (uint16)PNC_PN_VECTOR_BYTES; ++i) {
            pPnVector[i] = 0U;
        }
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return;
    }
    for (i = 0U; i < (uint16)PNC_PN_VECTOR_BYTES; ++i) {
        pPnVector[i] = 0U;
    }
    for (i = 0U; i < PNC_MAX_NUM; ++i) {
        const Pnc_ControlType *ctrl = &Pnc_Controls[i];

        if ((ctrl->Valid == TRUE) &&
            ((ctrl->ChannelMask & (uint8)(1U << ChannelIdx)) != 0U) &&
            (ctrl->State == PNC_STATE_ACTIVE) &&
            (ctrl->BitPos < (uint8)(PNC_PN_VECTOR_BYTES * 8U))) {
            pPnVector[ctrl->BitPos / 8U] |=
                (uint8)(1U << (ctrl->BitPos % 8U));
        }
    }
}

Std_ReturnType Pnc_ParseRxPnVector(uint8 ChannelIdx, const uint8 *pPnVector)
{
    uint16 i;

    if ((Pnc_Initialized == FALSE) || (pPnVector == NULL_PTR) ||
        (ChannelIdx >= PNC_CHANNEL_NUM)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < PNC_MAX_NUM; ++i) {
        Pnc_ControlType *ctrl = &Pnc_Controls[i];
        boolean pnActive;

        if ((ctrl->Valid == FALSE) ||
            ((ctrl->ChannelMask & (uint8)(1U << ChannelIdx)) == 0U) ||
            (ctrl->BitPos >= (uint8)(PNC_PN_VECTOR_BYTES * 8U))) {
            continue;
        }
        pnActive = ((pPnVector[ctrl->BitPos / 8U] >>
                     (ctrl->BitPos % 8U)) & 0x01U) != 0U ? TRUE : FALSE;
        if (pnActive == TRUE) {
            if (ctrl->RemoteRequest == FALSE) {
                ++Pnc_Statistics.RemoteWakeups;
            }
            ctrl->RemoteRequest = TRUE;
            ctrl->RemoteTimer = Pnc_RemoteTimeoutCycles;
            Pnc_Activate(ctrl);
            if (i < (uint16)COMM_NUM_PNCS) {
                (void)ComM_RequestPNC((uint8)i);
            }
        }
    }
    return E_OK;
}

Std_ReturnType Pnc_CalcTxPnValue(uint8 ChannelIdx, uint32 *pPnValue)
{
    uint8 vector[PNC_PN_VECTOR_BYTES];
    uint32 value = 0UL;
    uint8 i;

    if (pPnValue == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *pPnValue = 0UL;
    if ((Pnc_Initialized == FALSE) || (ChannelIdx >= PNC_CHANNEL_NUM)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_TRANSMIT,
                       (Pnc_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                  : BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Pnc_CalcTxPnVector(ChannelIdx, vector);
    for (i = 0U; i < PNC_PN_VECTOR_BYTES; ++i) {
        value |= ((uint32)vector[i] << (8U * i));
    }
    *pPnValue = value;
    return E_OK;
}

Std_ReturnType Pnc_ParseRxPnValue(uint8 ChannelIdx, uint32 pnValue)
{
    uint8 vector[PNC_PN_VECTOR_BYTES];
    uint8 i;

    for (i = 0U; i < PNC_PN_VECTOR_BYTES; ++i) {
        vector[i] = (uint8)((pnValue >> (8U * i)) & 0xFFU);
    }
    return Pnc_ParseRxPnVector(ChannelIdx, vector);
}

Std_ReturnType Pnc_SetPrepareSleepTime(uint16 cycles)
{
    if ((Pnc_Initialized == FALSE) || (cycles == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_SET_MODE,
                       (Pnc_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                  : BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    Pnc_PrepareSleepCycles = cycles;
    return E_OK;
}

Std_ReturnType Pnc_SetRemoteTimeout(uint16 cycles)
{
    if ((Pnc_Initialized == FALSE) || (cycles == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_SET_MODE,
                       (Pnc_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                  : BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    Pnc_RemoteTimeoutCycles = cycles;
    return E_OK;
}

Std_ReturnType Pnc_GetStatistics(Pnc_StatisticsType *stats)
{
    if ((Pnc_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_GET_MODE,
                       (Pnc_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                  : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = Pnc_Statistics;
    return E_OK;
}

void Pnc_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_PNC, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_PNC;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
