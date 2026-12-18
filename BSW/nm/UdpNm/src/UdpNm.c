/**
 * @file    UdpNm.c
 * @brief   UdpNm 实现：10 字节标准 NM PDU + 重复报文/超时 + PNC/ComM/SOME/IP-SD。
 */

#include "UdpNm.h"
#include "PduR.h"
#include "ComM.h"
#include "SomeIp.h"
#include "Pnc.h"
#include "Det.h"

typedef struct UdpNm_ChannelType_tag {
    UdpNm_StateType state;
    uint32 repeatTimer;
    uint32 cycleTimer;
    uint32 timeoutTimer;
    uint32 sleepTimer;
    boolean networkRequested;
    boolean passiveWakeup;
    boolean nmPduReceived;
    boolean wakeUpBit;
    uint8 repeatCounter;
    uint8 nodeId;
    uint32 pncVector;
    uint32 pncTimer;
    uint32 pncFilter;
    uint32 pncSdMask;
    uint16 sdServiceId;
    uint16 sdInstanceId;
    boolean sdMappingEnabled;
    boolean sdServiceActive;
    uint8 userData[UDPNM_USER_DATA_LENGTH];
    uint8 pdu[UDPNM_PDU_LENGTH];
} UdpNm_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static UdpNm_ChannelType UdpNm_Channels[UDPNM_NUM_CHANNELS];
static UdpNm_StatisticsType UdpNm_Statistics;
static ComM_ModeType UdpNm_ComMode;
static boolean UdpNm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define UDPNM_WEAK  __attribute__((weak))
#else
#define UDPNM_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

UDPNM_WEAK Std_ReturnType UdpNm_Hal_Transmit(uint8 channel, const uint8 *data,
                                             uint8 length)
{
    (void)channel;
    (void)data;
    (void)length;
    return E_OK;
}

static uint32 UdpNm_MsToCycles(uint32 ms)
{
    uint32 period = (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;
    uint32 cycles;

    if (period == 0UL) {
        period = 1UL;
    }
    if (ms == 0UL) {
        return 0UL;
    }
    cycles = (ms + period - 1UL) / period;
    return (cycles == 0UL) ? 1UL : cycles;
}

static ComM_ModeType UdpNm_ChannelRequestedMode(const UdpNm_ChannelType *nm)
{
    if ((nm->state == UDPNM_STATE_NORMAL) ||
        (nm->state == UDPNM_STATE_READY_SLEEP)) {
        return COMM_FULL_COMMUNICATION;
    }
    if ((nm->state == UDPNM_STATE_PREPARE_BUS_SLEEP) ||
        (nm->state == UDPNM_STATE_READY_BUS_SLEEP)) {
        return COMM_SILENT_COMMUNICATION;
    }
    return COMM_NO_COMMUNICATION;
}

static void UdpNm_SyncComMode(void)
{
    ComM_ModeType mode = COMM_NO_COMMUNICATION;
    uint8 ch;

    for (ch = 0U; ch < UDPNM_NUM_CHANNELS; ++ch) {
        ComM_ModeType chMode =
            UdpNm_ChannelRequestedMode(&UdpNm_Channels[ch]);
        if (chMode > mode) {
            mode = chMode;
        }
    }
    if (mode != UdpNm_ComMode) {
        if (mode == COMM_FULL_COMMUNICATION) {
            ComM_Nm_NetworkMode(UDPNM_COMM_CHANNEL);
        } else if (mode == COMM_SILENT_COMMUNICATION) {
            ComM_Nm_PrepareBusSleepMode(UDPNM_COMM_CHANNEL);
        } else {
            ComM_Nm_BusSleepMode(UDPNM_COMM_CHANNEL);
        }
        UdpNm_ComMode = mode;
    }
}

static void UdpNm_BuildPdu(uint8 channel)
{
    UdpNm_ChannelType *nm = &UdpNm_Channels[channel];
    uint8 control = 0U;
    uint8 i;
    uint32 txPnc = nm->pncVector;

    if (Pnc_IsInitialized() == TRUE) {
        uint32 localPnc = 0UL;

        if (Pnc_CalcTxPnValue(channel, &localPnc) == E_OK) {
            txPnc |= localPnc;
        }
    }
    if (nm->repeatCounter > 0U) {
        control |= UDPNM_CTRL_REPEAT_MSG_REQ;
    }
    if (nm->networkRequested == TRUE) {
        control |= UDPNM_CTRL_NM_DATA_BIT;
    }
    if ((nm->state == UDPNM_STATE_READY_SLEEP) ||
        (nm->state == UDPNM_STATE_READY_BUS_SLEEP) ||
        (nm->state == UDPNM_STATE_PREPARE_BUS_SLEEP)) {
        control |= UDPNM_CTRL_READY_SLEEP_BIT;
    }
    if (nm->wakeUpBit == TRUE) {
        control |= UDPNM_CTRL_WAKEUP_BIT;
    }
    nm->pdu[0] = control;
    nm->pdu[1] = nm->nodeId;
    for (i = 0U; i < UDPNM_USER_DATA_LENGTH; ++i) {
        nm->pdu[2U + i] = nm->userData[i];
    }
    nm->pdu[UDPNM_PN_OFFSET] = (uint8)(txPnc >> 24U);
    nm->pdu[UDPNM_PN_OFFSET + 1U] = (uint8)((txPnc >> 16U) & 0xFFU);
    nm->pdu[UDPNM_PN_OFFSET + 2U] = (uint8)((txPnc >> 8U) & 0xFFU);
    nm->pdu[UDPNM_PN_OFFSET + 3U] = (uint8)(txPnc & 0xFFU);
}

static void UdpNm_SendPdu(uint8 channel)
{
    UdpNm_ChannelType *nm = &UdpNm_Channels[channel];
    PduInfoType info;
    Std_ReturnType ret;

    UdpNm_BuildPdu(channel);
    info.SduDataPtr = nm->pdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = UDPNM_PDU_LENGTH;
    ret = PduR_Transmit((PduIdType)(16U + channel), &info);
    if (ret != E_OK) {
        ret = UdpNm_Hal_Transmit(channel, nm->pdu, UDPNM_PDU_LENGTH);
    }
    if (ret == E_OK) {
        ++UdpNm_Statistics.TxFrames;
    }
    nm->wakeUpBit = FALSE;
}

static void UdpNm_EnterNormal(uint8 channel, boolean fromWakeup)
{
    UdpNm_ChannelType *nm = &UdpNm_Channels[channel];

    nm->state = UDPNM_STATE_NORMAL;
    nm->repeatCounter = 3U;
    nm->repeatTimer = 0UL;
    nm->cycleTimer = 0UL;
    nm->timeoutTimer = 0UL;
    nm->sleepTimer = 0UL;
    nm->nmPduReceived = FALSE;
    if (fromWakeup == TRUE) {
        nm->wakeUpBit = TRUE;
        ++UdpNm_Statistics.Wakeups;
    }
}

static void UdpNm_UpdateSdCooperation(uint8 channel)
{
    UdpNm_ChannelType *nm = &UdpNm_Channels[channel];
    boolean active;

    if ((nm->sdMappingEnabled == FALSE) || (nm->pncSdMask == 0UL)) {
        return;
    }
    active = ((nm->pncVector & nm->pncSdMask) != 0UL) ? TRUE : FALSE;
    if ((active == TRUE) && (nm->sdServiceActive == FALSE)) {
        if (SomeIpSd_OfferService(nm->sdServiceId, nm->sdInstanceId) == E_OK) {
            nm->sdServiceActive = TRUE;
        }
    } else if ((active == FALSE) && (nm->sdServiceActive == TRUE)) {
        if (SomeIpSd_StopOfferService(nm->sdServiceId,
                                      nm->sdInstanceId) == E_OK) {
            nm->sdServiceActive = FALSE;
        }
    } else {
        /* 状态未变化。 */
    }
}

void UdpNm_Init(void)
{
    uint8 ch;
    uint8 i;

    if (UdpNm_ComMode != COMM_NO_COMMUNICATION) {
        ComM_Nm_BusSleepMode(UDPNM_COMM_CHANNEL);
    }
    for (ch = 0U; ch < UDPNM_NUM_CHANNELS; ++ch) {
        if ((UdpNm_Channels[ch].sdMappingEnabled == TRUE) &&
            (UdpNm_Channels[ch].sdServiceActive == TRUE)) {
            (void)SomeIpSd_StopOfferService(UdpNm_Channels[ch].sdServiceId,
                                            UdpNm_Channels[ch].sdInstanceId);
        }
        UdpNm_Channels[ch].state = UDPNM_STATE_BUS_SLEEP;
        UdpNm_Channels[ch].repeatTimer = 0UL;
        UdpNm_Channels[ch].cycleTimer = 0UL;
        UdpNm_Channels[ch].timeoutTimer = 0UL;
        UdpNm_Channels[ch].sleepTimer = 0UL;
        UdpNm_Channels[ch].networkRequested = FALSE;
        UdpNm_Channels[ch].passiveWakeup = FALSE;
        UdpNm_Channels[ch].nmPduReceived = FALSE;
        UdpNm_Channels[ch].wakeUpBit = FALSE;
        UdpNm_Channels[ch].repeatCounter = 0U;
        UdpNm_Channels[ch].nodeId = (uint8)(0x50U + ch);
        UdpNm_Channels[ch].pncVector = 0UL;
        UdpNm_Channels[ch].pncTimer = 0UL;
        UdpNm_Channels[ch].pncFilter = 0xFFFFFFFFUL;
        UdpNm_Channels[ch].pncSdMask = 0UL;
        UdpNm_Channels[ch].sdServiceId = 0U;
        UdpNm_Channels[ch].sdInstanceId = 0U;
        UdpNm_Channels[ch].sdMappingEnabled = FALSE;
        UdpNm_Channels[ch].sdServiceActive = FALSE;
        for (i = 0U; i < UDPNM_USER_DATA_LENGTH; ++i) {
            UdpNm_Channels[ch].userData[i] = 0U;
        }
        for (i = 0U; i < UDPNM_PDU_LENGTH; ++i) {
            UdpNm_Channels[ch].pdu[i] = 0U;
        }
        UdpNm_BuildPdu(ch);
    }
    UdpNm_Statistics.TxFrames = 0UL;
    UdpNm_Statistics.RxFrames = 0UL;
    UdpNm_Statistics.Wakeups = 0UL;
    UdpNm_Statistics.Sleeps = 0UL;
    UdpNm_Statistics.MessageTimeouts = 0UL;
    UdpNm_ComMode = COMM_NO_COMMUNICATION;
    ComM_SetPncNmMask(0UL);
    UdpNm_Initialized = TRUE;
}

void UdpNm_MainFunction(void)
{
    uint8 ch;
    uint32 aggregatePnc = 0UL;

    if (UdpNm_Initialized == FALSE) {
        return;
    }
    for (ch = 0U; ch < UDPNM_NUM_CHANNELS; ++ch) {
        UdpNm_ChannelType *nm = &UdpNm_Channels[ch];
        const uint32 repeatCycles = UdpNm_MsToCycles(100UL);
        const uint32 cycleCycles = UdpNm_MsToCycles(500UL);
        const uint32 timeoutCycles = UdpNm_MsToCycles(2000UL);
        const uint32 readySleepCycles = UdpNm_MsToCycles(1500UL);

        if (nm->pncVector != 0UL) {
            ++nm->pncTimer;
            if (nm->pncTimer >= timeoutCycles) {
                nm->pncVector = 0UL;
                nm->pncTimer = 0UL;
            }
        } else {
            nm->pncTimer = 0UL;
        }
        switch (nm->state) {
        case UDPNM_STATE_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                nm->passiveWakeup = FALSE;
                UdpNm_EnterNormal(ch, TRUE);
            }
            break;

        case UDPNM_STATE_NORMAL:
            if (nm->networkRequested == TRUE) {
                nm->timeoutTimer = 0UL;
                nm->nmPduReceived = FALSE;
            } else if (nm->nmPduReceived == TRUE) {
                nm->nmPduReceived = FALSE;
                nm->timeoutTimer = 0UL;
            } else if (++nm->timeoutTimer >= timeoutCycles) {
                nm->state = UDPNM_STATE_READY_SLEEP;
                nm->sleepTimer = 0UL;
                nm->nmPduReceived = FALSE;
                nm->pncVector = 0UL;
                nm->pncTimer = 0UL;
                ++UdpNm_Statistics.MessageTimeouts;
                break;
            } else {
                /* 保持 NORMAL。 */
            }
            if (nm->repeatCounter > 0U) {
                ++nm->repeatTimer;
                if (nm->repeatTimer >= repeatCycles) {
                    nm->repeatTimer = 0UL;
                    UdpNm_SendPdu(ch);
                    --nm->repeatCounter;
                }
            } else {
                ++nm->cycleTimer;
                if (nm->cycleTimer >= cycleCycles) {
                    nm->cycleTimer = 0UL;
                    UdpNm_SendPdu(ch);
                }
            }
            break;

        case UDPNM_STATE_READY_SLEEP:
            ++nm->sleepTimer;
            if ((nm->networkRequested == TRUE) ||
                (nm->nmPduReceived == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                boolean fromPassive = nm->passiveWakeup;

                nm->passiveWakeup = FALSE;
                nm->nmPduReceived = FALSE;
                UdpNm_EnterNormal(ch, fromPassive);
            } else if (nm->sleepTimer >= readySleepCycles) {
                nm->state = UDPNM_STATE_PREPARE_BUS_SLEEP;
                nm->sleepTimer = 0UL;
            } else {
                /* 保持 READY_SLEEP。 */
            }
            break;

        case UDPNM_STATE_PREPARE_BUS_SLEEP:
            nm->state = UDPNM_STATE_READY_BUS_SLEEP;
            nm->sleepTimer = 0UL;
            break;

        case UDPNM_STATE_READY_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->nmPduReceived == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                boolean fromPassive = nm->passiveWakeup;

                nm->passiveWakeup = FALSE;
                nm->nmPduReceived = FALSE;
                UdpNm_EnterNormal(ch, fromPassive);
            } else {
                ++nm->sleepTimer;
                if (nm->sleepTimer >= readySleepCycles) {
                    nm->state = UDPNM_STATE_BUS_SLEEP;
                    nm->passiveWakeup = FALSE;
                    nm->wakeUpBit = FALSE;
                    nm->pncVector = 0UL;
                    nm->pncTimer = 0UL;
                    nm->nmPduReceived = FALSE;
                    ++UdpNm_Statistics.Sleeps;
                }
            }
            break;

        default:
            nm->state = UDPNM_STATE_BUS_SLEEP;
            break;
        }
        UdpNm_UpdateSdCooperation(ch);
        aggregatePnc |= nm->pncVector;
    }
    UdpNm_SyncComMode();
    ComM_SetPncNmMask(aggregatePnc);
}

Std_ReturnType UdpNm_NetworkRequest(uint8 channel)
{
    if ((channel >= UDPNM_NUM_CHANNELS) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    UdpNm_Channels[channel].networkRequested = TRUE;
    return E_OK;
}

Std_ReturnType UdpNm_NetworkRelease(uint8 channel)
{
    if ((channel >= UDPNM_NUM_CHANNELS) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    UdpNm_Channels[channel].networkRequested = FALSE;
    return E_OK;
}

Std_ReturnType UdpNm_PassiveStartUp(uint8 channel)
{
    if ((channel >= UDPNM_NUM_CHANNELS) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (UdpNm_Channels[channel].state != UDPNM_STATE_NORMAL) {
        UdpNm_Channels[channel].passiveWakeup = TRUE;
    }
    return E_OK;
}

uint8 UdpNm_GetState(uint8 channel)
{
    if ((channel >= UDPNM_NUM_CHANNELS) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return UDPNM_STATE_BUS_SLEEP;
    }
    return UdpNm_Channels[channel].state;
}

Std_ReturnType UdpNm_SetNodeId(uint8 channel, uint8 NodeId)
{
    if ((channel >= UDPNM_NUM_CHANNELS) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    UdpNm_Channels[channel].nodeId = NodeId;
    return E_OK;
}

uint8 UdpNm_GetNodeId(uint8 channel)
{
    if ((channel >= UDPNM_NUM_CHANNELS) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return 0U;
    }
    return UdpNm_Channels[channel].nodeId;
}

Std_ReturnType UdpNm_GetPduData(uint8 channel, uint8 *data, uint8 *length)
{
    uint8 i;

    if ((UdpNm_Initialized == FALSE) || (channel >= UDPNM_NUM_CHANNELS) ||
        (data == NULL_PTR) || (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    UdpNm_BuildPdu(channel);
    for (i = 0U; i < UDPNM_PDU_LENGTH; ++i) {
        data[i] = UdpNm_Channels[channel].pdu[i];
    }
    *length = UDPNM_PDU_LENGTH;
    return E_OK;
}

Std_ReturnType UdpNm_SetUserData(uint8 channel, const uint8 *data, uint8 length)
{
    uint8 i;

    if ((channel >= UDPNM_NUM_CHANNELS) || (data == NULL_PTR) ||
        (length > UDPNM_USER_DATA_LENGTH) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        UdpNm_Channels[channel].userData[i] = data[i];
    }
    return E_OK;
}

void UdpNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % UDPNM_NUM_CHANNELS);
    UdpNm_ChannelType *nm;
    uint8 i;
    uint8 copyLen;
    uint32 pnc = 0UL;

    if ((UdpNm_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < UDPNM_PDU_LENGTH)) {
        return;
    }
    nm = &UdpNm_Channels[channel];
    copyLen = UDPNM_PDU_LENGTH;
    for (i = 0U; i < copyLen; ++i) {
        nm->pdu[i] = PduInfoPtr->SduDataPtr[i];
    }
    pnc = ((uint32)nm->pdu[UDPNM_PN_OFFSET] << 24U) |
          ((uint32)nm->pdu[UDPNM_PN_OFFSET + 1U] << 16U) |
          ((uint32)nm->pdu[UDPNM_PN_OFFSET + 2U] << 8U) |
          (uint32)nm->pdu[UDPNM_PN_OFFSET + 3U];
    nm->pncVector = pnc & nm->pncFilter;
    if (Pnc_IsInitialized() == TRUE) {
        (void)Pnc_ParseRxPnValue(channel, nm->pncVector);
    }
    nm->pncTimer = 0UL;
    nm->timeoutTimer = 0UL;
    nm->nmPduReceived = TRUE;
    ++UdpNm_Statistics.RxFrames;

    if (nm->state == UDPNM_STATE_BUS_SLEEP) {
        UdpNm_EnterNormal(channel, TRUE);
    } else if ((nm->state == UDPNM_STATE_READY_SLEEP) ||
               (nm->state == UDPNM_STATE_READY_BUS_SLEEP) ||
               (nm->state == UDPNM_STATE_PREPARE_BUS_SLEEP)) {
        nm->nmPduReceived = TRUE;
    } else {
        /* NORMAL 由主函数复位超时。 */
    }
    UdpNm_UpdateSdCooperation(channel);
    UdpNm_SyncComMode();
}

void UdpNm_TxConfirmation(PduIdType TxPduId)
{
    (void)TxPduId;
}

uint32 UdpNm_GetPncVector(uint8 channel)
{
    if ((channel >= UDPNM_NUM_CHANNELS) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return 0UL;
    }
    return UdpNm_Channels[channel].pncVector;
}

Std_ReturnType UdpNm_SetPncFilterMask(uint8 channel, uint32 mask)
{
    if ((channel >= UDPNM_NUM_CHANNELS) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    UdpNm_Channels[channel].pncFilter = mask;
    return E_OK;
}

Std_ReturnType UdpNm_SetPncSdMapping(uint8 channel, uint32 pncMask,
                                     uint16 serviceId, uint16 instanceId)
{
    UdpNm_ChannelType *nm;

    if ((channel >= UDPNM_NUM_CHANNELS) || (UdpNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    nm = &UdpNm_Channels[channel];
    if ((nm->sdMappingEnabled == TRUE) && (nm->sdServiceActive == TRUE) &&
        ((pncMask != nm->pncSdMask) || (serviceId != nm->sdServiceId) ||
         (instanceId != nm->sdInstanceId))) {
        (void)SomeIpSd_StopOfferService(nm->sdServiceId, nm->sdInstanceId);
        nm->sdServiceActive = FALSE;
    }
    if (pncMask == 0UL) {
        nm->sdMappingEnabled = FALSE;
        nm->pncSdMask = 0UL;
        nm->sdServiceId = 0U;
        nm->sdInstanceId = 0U;
        nm->sdServiceActive = FALSE;
    } else {
        nm->sdMappingEnabled = TRUE;
        nm->pncSdMask = pncMask;
        nm->sdServiceId = serviceId;
        nm->sdInstanceId = instanceId;
        UdpNm_UpdateSdCooperation(channel);
    }
    return E_OK;
}

Std_ReturnType UdpNm_GetStatistics(UdpNm_StatisticsType *stats)
{
    if ((UdpNm_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_GET_MODE,
                       (UdpNm_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                    : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = UdpNm_Statistics;
    return E_OK;
}

void UdpNm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_UDPNM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_UDPNM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
