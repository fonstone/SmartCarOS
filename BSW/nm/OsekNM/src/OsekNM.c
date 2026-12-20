/**
 * @file    OsekNM.c
 * @brief   OsekNM 实现：直接/环模式状态机 + 环令牌传递与丢失恢复 + OSEK PDU。
 */

#include "OsekNM.h"
#include "CanIf.h"
#include "ComM.h"
#include "PduR.h"
#include "Det.h"

typedef struct OsekNM_ChannelType_tag {
    OsekNM_StateType state;
    OsekNM_ModeType  mode;
    uint16           repeatTimer;
    uint16           cycleTimer;
    uint16           timeoutTimer;
    uint16           sleepTimer;
    uint16           tokenTimer;
    boolean          networkRequested;
    boolean          passiveWakeup;
    boolean          ringMessage;
    boolean          tokenHeld;
    uint8            repeatCounter;
    uint8            nodeId;
    uint8            predecessorId;
    uint8            pdu[OSEKNM_FRAME_LENGTH];
} OsekNM_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

typedef struct OsekNM_ChannelMapType_tag {
    uint8     comChannel;
    PduIdType pduRId;
    PduIdType canIfId;
    boolean   valid;
} OsekNM_ChannelMapType;

static OsekNM_ChannelType OsekNM_Channels[OSEKNM_NUM_CHANNELS];
static OsekNM_ChannelMapType OsekNM_ChannelMap[OSEKNM_NUM_CHANNELS];
static OsekNM_StatisticsType OsekNM_Statistics;
static boolean OsekNM_ComActive[OSEKNM_NUM_CHANNELS];
static boolean OsekNM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define OSEKNM_WEAK     __attribute__((weak))
#else
#define OSEKNM_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

OSEKNM_WEAK Std_ReturnType OsekNM_Hal_Transmit(uint8 channel,
                                               const uint8 *data,
                                               uint16 length)
{
    (void)channel;
    (void)data;
    (void)length;
    return E_OK;
}

static uint32 OsekNM_Cycles(uint16 legacyCycles)
{
    uint32 period = (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;
    uint32 ms = (uint32)legacyCycles * 10UL;
    uint32 cycles;

    if (period == 0UL) {
        period = 1UL;
    }
    cycles = (ms + period - 1UL) / period;
    return (cycles == 0UL) ? 1UL : cycles;
}

static void OsekNM_ComNetworkMode(uint8 channel)
{
    if ((OsekNM_ChannelMap[channel].valid != FALSE) &&
        (OsekNM_ChannelMap[channel].comChannel < 2U)) {
        ComM_Nm_NetworkMode(OsekNM_ChannelMap[channel].comChannel);
        OsekNM_ComActive[channel] = TRUE;
    }
}

static void OsekNM_ComPrepareBusSleep(uint8 channel)
{
    if ((OsekNM_ChannelMap[channel].valid != FALSE) &&
        (OsekNM_ChannelMap[channel].comChannel < 2U)) {
        ComM_Nm_PrepareBusSleepMode(OsekNM_ChannelMap[channel].comChannel);
        OsekNM_ComActive[channel] = TRUE;
    }
}

static void OsekNM_ComBusSleep(uint8 channel)
{
    if ((OsekNM_ChannelMap[channel].valid != FALSE) &&
        (OsekNM_ChannelMap[channel].comChannel < 2U)) {
        ComM_Nm_BusSleepMode(OsekNM_ChannelMap[channel].comChannel);
        OsekNM_ComActive[channel] = FALSE;
    }
}

static void OsekNM_BuildPdu(uint8 channel)
{
    OsekNM_ChannelType *nm = &OsekNM_Channels[channel];
    uint8 i;

    nm->pdu[0] = nm->nodeId;
    nm->pdu[1] = (nm->networkRequested == TRUE) ? (uint8)0x01U : (uint8)0x00U;
    for (i = 2U; i < OSEKNM_FRAME_LENGTH; ++i) {
        nm->pdu[i] = 0U;
    }
}

static void OsekNM_SendRing(uint8 channel)
{
    OsekNM_ChannelType *nm = &OsekNM_Channels[channel];
    PduInfoType info;
    Std_ReturnType ret = E_NOT_OK;

    OsekNM_BuildPdu(channel);
    if (OsekNM_ChannelMap[channel].valid == FALSE) {
        return;
    }
    info.SduDataPtr = nm->pdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)OSEKNM_FRAME_LENGTH;
    if ((OsekNM_ChannelMap[channel].pduRId != (PduIdType)0xFFFFU) &&
        (PduR_IsInitialized() == TRUE)) {
        ret = PduR_Transmit(OsekNM_ChannelMap[channel].pduRId, &info);
    }
    if ((ret != E_OK) &&
        (OsekNM_ChannelMap[channel].canIfId != (PduIdType)0xFFFFU) &&
        (CanIf_IsInitialized() == TRUE)) {
        ret = CanIf_Transmit(OsekNM_ChannelMap[channel].canIfId, &info);
    }
    if (ret != E_OK) {
        ret = OsekNM_Hal_Transmit(channel, nm->pdu, OSEKNM_FRAME_LENGTH);
    }
    if (ret == E_OK) {
        ++OsekNM_Statistics.TxFrames;
        if (nm->mode == OSEKNM_MODE_RING) {
            nm->tokenHeld = FALSE;
            nm->tokenTimer = 0U;
        }
    }
}

void OsekNM_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < OSEKNM_NUM_CHANNELS; ++ch) {
        if (OsekNM_ComActive[ch] == TRUE) {
            ComM_Nm_BusSleepMode(ch);
            OsekNM_ComActive[ch] = FALSE;
        }
        OsekNM_Channels[ch].state = OSEKNM_STATE_BUS_SLEEP;
        OsekNM_Channels[ch].mode = OSEKNM_MODE_DIRECT;
        OsekNM_Channels[ch].repeatTimer = 0U;
        OsekNM_Channels[ch].cycleTimer = 0U;
        OsekNM_Channels[ch].timeoutTimer = 0U;
        OsekNM_Channels[ch].sleepTimer = 0U;
        OsekNM_Channels[ch].tokenTimer = 0U;
        OsekNM_Channels[ch].networkRequested = FALSE;
        OsekNM_Channels[ch].passiveWakeup = FALSE;
        OsekNM_Channels[ch].ringMessage = FALSE;
        OsekNM_Channels[ch].tokenHeld = FALSE;
        OsekNM_Channels[ch].repeatCounter = 0U;
        OsekNM_Channels[ch].nodeId = (uint8)(OSEKNM_NODE_ID_BASE + ch);
        OsekNM_Channels[ch].predecessorId =
            (uint8)(OSEKNM_NODE_ID_BASE + ((ch == 0U) ? 0xFFU : (ch - 1U)));
        for (i = 0U; i < OSEKNM_FRAME_LENGTH; ++i) {
            OsekNM_Channels[ch].pdu[i] = 0U;
        }
        OsekNM_BuildPdu(ch);
        OsekNM_ChannelMap[ch].comChannel = ch;
        OsekNM_ChannelMap[ch].pduRId = (ch < 2U)
            ? (PduIdType)(OSEKNM_NM_PDU_BASE + (PduIdType)ch)
            : (PduIdType)0xFFFFU;
        OsekNM_ChannelMap[ch].canIfId = (ch < 2U)
            ? (PduIdType)(OSEKNM_NM_PDU_BASE + (PduIdType)ch)
            : (PduIdType)0xFFFFU;
        OsekNM_ChannelMap[ch].valid = (ch < 2U) ? TRUE : FALSE;
    }
    OsekNM_Statistics.TxFrames = 0UL;
    OsekNM_Statistics.RxFrames = 0UL;
    OsekNM_Statistics.TokenLostRecovered = 0UL;
    OsekNM_Statistics.Wakeups = 0UL;
    OsekNM_Statistics.Sleeps = 0UL;
    OsekNM_Initialized = TRUE;
}

void OsekNM_MainFunction(void)
{
    uint8 ch;

    if (OsekNM_Initialized == FALSE) {
        return;
    }
    for (ch = 0U; ch < OSEKNM_NUM_CHANNELS; ++ch) {
        OsekNM_ChannelType *nm = &OsekNM_Channels[ch];

        switch (nm->state) {
        case OSEKNM_STATE_OFF:
            nm->state = OSEKNM_STATE_BUS_SLEEP;
            break;

        case OSEKNM_STATE_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->ringMessage == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                nm->state = OSEKNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->cycleTimer = 0U;
                nm->timeoutTimer = 0U;
                nm->tokenTimer = 0U;
                nm->repeatCounter = 3U;
                nm->passiveWakeup = FALSE;
                nm->tokenHeld =
                    (nm->mode == OSEKNM_MODE_DIRECT) ? TRUE : FALSE;
                ++OsekNM_Statistics.Wakeups;
                OsekNM_ComNetworkMode(ch);
            }
            break;

        case OSEKNM_STATE_NORMAL:
            if ((nm->networkRequested == TRUE) ||
                (nm->ringMessage == TRUE)) {
                nm->timeoutTimer = 0U;
            } else if (++nm->timeoutTimer >=
                       (uint16)OsekNM_Cycles(OSEKNM_TIMEOUT_CYCLES)) {
                nm->state = OSEKNM_STATE_READY_SLEEP;
                nm->sleepTimer = 0U;
                break;
            } else {
                /* 保持 NORMAL。 */
            }
            if (nm->mode == OSEKNM_MODE_RING) {
                if (nm->tokenHeld == FALSE) {
                    ++nm->tokenTimer;
                    if (nm->tokenTimer >=
                        (uint16)OsekNM_Cycles(OSEKNM_TOKEN_TIMEOUT_CYCLES)) {
                        nm->tokenHeld = TRUE;
                        nm->tokenTimer = 0U;
                        ++OsekNM_Statistics.TokenLostRecovered;
                    }
                } else {
                    /* 持有令牌，按重复/周期节奏发送。 */
                }
            } else {
                nm->tokenHeld = TRUE;
            }
            if (nm->tokenHeld == TRUE) {
                if (nm->repeatCounter > 0U) {
                    ++nm->repeatTimer;
                    if (nm->repeatTimer >=
                        (uint16)OsekNM_Cycles(OSEKNM_REPEAT_CYCLES)) {
                        nm->repeatTimer = 0U;
                        OsekNM_SendRing(ch);
                        --nm->repeatCounter;
                    }
                } else {
                    ++nm->cycleTimer;
                    if (nm->cycleTimer >=
                        (uint16)OsekNM_Cycles(OSEKNM_CYCLE_CYCLES)) {
                        nm->cycleTimer = 0U;
                        OsekNM_SendRing(ch);
                    }
                }
            }
            break;

        case OSEKNM_STATE_READY_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->ringMessage == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                nm->state = OSEKNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->cycleTimer = 0U;
                nm->timeoutTimer = 0U;
                nm->tokenTimer = 0U;
                nm->repeatCounter = 3U;
                nm->passiveWakeup = FALSE;
                if (nm->mode == OSEKNM_MODE_DIRECT) {
                    nm->tokenHeld = TRUE;
                } else if (nm->ringMessage == FALSE) {
                    nm->tokenHeld = FALSE;
                } else {
                    /* 保留 RX 已置位的令牌标志。 */
                }
                OsekNM_ComNetworkMode(ch);
            } else if (++nm->sleepTimer >=
                       (uint16)OsekNM_Cycles(OSEKNM_WAIT_SLEEP_CYCLES)) {
                nm->state = OSEKNM_STATE_PREPARE_BUS_SLEEP;
            } else {
                /* 保持 READY_SLEEP。 */
            }
            break;

        case OSEKNM_STATE_PREPARE_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->ringMessage == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                nm->state = OSEKNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->cycleTimer = 0U;
                nm->timeoutTimer = 0U;
                nm->tokenTimer = 0U;
                nm->repeatCounter = 3U;
                nm->passiveWakeup = FALSE;
                if (nm->mode == OSEKNM_MODE_DIRECT) {
                    nm->tokenHeld = TRUE;
                } else if (nm->ringMessage == FALSE) {
                    nm->tokenHeld = FALSE;
                } else {
                    /* 保留 RX 已置位的令牌标志。 */
                }
                OsekNM_ComNetworkMode(ch);
            } else {
                OsekNM_ComPrepareBusSleep(ch);
                nm->state = OSEKNM_STATE_BUS_SLEEP;
                nm->repeatTimer = 0U;
                nm->cycleTimer = 0U;
                nm->timeoutTimer = 0U;
                nm->sleepTimer = 0U;
                nm->tokenHeld = FALSE;
                nm->tokenTimer = 0U;
                ++OsekNM_Statistics.Sleeps;
                OsekNM_ComBusSleep(ch);
            }
            break;

        default:
            nm->state = OSEKNM_STATE_OFF;
            break;
        }
        nm->ringMessage = FALSE;
    }
}

Std_ReturnType OsekNM_NetworkRequest(uint8 channel)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    OsekNM_Channels[channel].networkRequested = TRUE;
    return E_OK;
}

Std_ReturnType OsekNM_NetworkRelease(uint8 channel)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    OsekNM_Channels[channel].networkRequested = FALSE;
    return E_OK;
}

Std_ReturnType OsekNM_PassiveStartUp(uint8 channel)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (OsekNM_Channels[channel].state != OSEKNM_STATE_NORMAL) {
        OsekNM_Channels[channel].passiveWakeup = TRUE;
    }
    return E_OK;
}

uint8 OsekNM_GetState(uint8 channel)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return OSEKNM_STATE_OFF;
    }
    return OsekNM_Channels[channel].state;
}

Std_ReturnType OsekNM_SetMode(uint8 channel, OsekNM_ModeType mode)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS) || (mode > OSEKNM_MODE_RING)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    OsekNM_Channels[channel].mode = mode;
    OsekNM_Channels[channel].tokenHeld =
        (mode == OSEKNM_MODE_DIRECT) ? TRUE : FALSE;
    OsekNM_Channels[channel].tokenTimer = 0U;
    return E_OK;
}

OsekNM_ModeType OsekNM_GetMode(uint8 channel)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return OSEKNM_MODE_DIRECT;
    }
    return OsekNM_Channels[channel].mode;
}

Std_ReturnType OsekNM_SetRingConfig(uint8 channel, uint8 nodeId,
                                    uint8 predecessorId)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    OsekNM_Channels[channel].nodeId = nodeId;
    OsekNM_Channels[channel].predecessorId = predecessorId;
    OsekNM_Channels[channel].tokenTimer = 0U;
    OsekNM_BuildPdu(channel);
    return E_OK;
}

Std_ReturnType OsekNM_SetNodeId(uint8 channel, uint8 nodeId)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    OsekNM_Channels[channel].nodeId = nodeId;
    return E_OK;
}

uint8 OsekNM_GetNodeId(uint8 channel)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return 0U;
    }
    return OsekNM_Channels[channel].nodeId;
}

void OsekNM_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % OSEKNM_NUM_CHANNELS);
    OsekNM_ChannelType *nm;
    uint8 i;

    if ((OsekNM_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength == 0U)) {
        return;
    }
    nm = &OsekNM_Channels[channel];
    for (i = 0U; (i < PduInfoPtr->SduLength) &&
                 (i < OSEKNM_FRAME_LENGTH); ++i) {
        nm->pdu[i] = PduInfoPtr->SduDataPtr[i];
    }
    nm->ringMessage = TRUE;
    nm->timeoutTimer = 0U;
    ++OsekNM_Statistics.RxFrames;

    if ((nm->state == OSEKNM_STATE_BUS_SLEEP) ||
        (nm->state == OSEKNM_STATE_OFF)) {
        nm->state = OSEKNM_STATE_NORMAL;
        nm->repeatTimer = 0U;
        nm->cycleTimer = 0U;
        nm->repeatCounter = 3U;
        ++OsekNM_Statistics.Wakeups;
        OsekNM_ComNetworkMode(channel);
    }
    if ((nm->mode == OSEKNM_MODE_RING) &&
        (nm->pdu[0] == nm->predecessorId)) {
        nm->tokenHeld = TRUE;
        nm->tokenTimer = 0U;
    }
}

void OsekNM_TxConfirmation(PduIdType TxPduId)
{
    (void)TxPduId;
}

Std_ReturnType OsekNM_GetPduData(uint8 channel, uint8 *data, uint8 *length)
{
    uint8 i;

    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS) || (data == NULL_PTR) ||
        (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    OsekNM_BuildPdu(channel);
    for (i = 0U; i < OSEKNM_FRAME_LENGTH; ++i) {
        data[i] = OsekNM_Channels[channel].pdu[i];
    }
    *length = OSEKNM_FRAME_LENGTH;
    return E_OK;
}

Std_ReturnType OsekNM_GetStatistics(OsekNM_StatisticsType *stats)
{
    if ((OsekNM_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_GET_MODE,
                       (OsekNM_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                     : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = OsekNM_Statistics;
    return E_OK;
}

Std_ReturnType OsekNM_SetChannelMapping(uint8 channel, uint8 comChannel,
                                        PduIdType pduRId, PduIdType canIfId)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS) || (comChannel >= 2U) ||
        (pduRId == (PduIdType)0xFFFFU) || (canIfId == (PduIdType)0xFFFFU)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_SET_MODE,
                       (channel >= OSEKNM_NUM_CHANNELS) ? BSW_E_PARAM_ID
                                                        : BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    OsekNM_ChannelMap[channel].comChannel = comChannel;
    OsekNM_ChannelMap[channel].pduRId = pduRId;
    OsekNM_ChannelMap[channel].canIfId = canIfId;
    OsekNM_ChannelMap[channel].valid = TRUE;
    return E_OK;
}

Std_ReturnType OsekNM_GetChannelMapping(uint8 channel, uint8 *comChannel,
                                        PduIdType *pduRId, PduIdType *canIfId,
                                        boolean *valid)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS) || (comChannel == NULL_PTR) ||
        (pduRId == NULL_PTR) || (canIfId == NULL_PTR) ||
        (valid == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_GET_MODE,
                       (OsekNM_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                     : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *comChannel = OsekNM_ChannelMap[channel].comChannel;
    *pduRId = OsekNM_ChannelMap[channel].pduRId;
    *canIfId = OsekNM_ChannelMap[channel].canIfId;
    *valid = OsekNM_ChannelMap[channel].valid;
    return E_OK;
}

void OsekNM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_OSEKNM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_OSEKNM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
