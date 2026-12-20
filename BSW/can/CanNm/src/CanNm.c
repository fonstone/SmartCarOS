/**
 * @file    CanNm.c
 * @brief   CanNm 实现：标准控制字节 + 重复报文 + 节点 ReadySleep + PN 向量。
 */

#include "CanNm.h"
#include "CanIf.h"
#include "ComM.h"
#include "PduR.h"
#include "Pnc.h"
#include "Det.h"

typedef struct CanNm_NodeType_tag {
    uint8   nodeId;
    boolean used;
    boolean online;
    boolean readySleep;
    uint32  timer;
} CanNm_NodeType;

typedef struct CanNm_ChannelType_tag {
    CanNm_StateType state;
    uint32          repeatTimer;
    uint32          cycleTimer;
    uint32          timeoutTimer;
    uint32          sleepTimer;
    boolean         networkRequested;
    boolean         passiveWakeup;
    boolean         nmPduReceived;
    boolean         allNodesReady;
    boolean         wakeUpBit;
    uint8           repeatCounter;
    uint8           nodeId;
    uint32          pncVector;
    uint32          pncFilter;
    uint8           userData[CANNM_USER_DATA_LENGTH];
    uint8           pdu[CANNM_PDU_LENGTH];
    CanNm_NodeType  nodes[CANNM_MAX_NODES];
} CanNm_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

typedef struct CanNm_ChannelMapType_tag {
    uint8     comChannel;
    PduIdType pduRId;
    PduIdType canIfId;
    boolean   valid;
} CanNm_ChannelMapType;

static CanNm_ChannelType CanNm_Channels[CANNM_NUM_CHANNELS];
static CanNm_ChannelMapType CanNm_ChannelMap[CANNM_NUM_CHANNELS];
static CanNm_StatisticsType CanNm_Statistics;
static boolean CanNm_ComActive[CANNM_NUM_CHANNELS];
static boolean CanNm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define CANNM_WEAK  __attribute__((weak))
#else
#define CANNM_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

CANNM_WEAK Std_ReturnType CanNm_Hal_Transmit(uint8 channel, const uint8 *data,
                                             uint16 length)
{
    (void)channel;
    (void)data;
    (void)length;
    return E_OK;
}

static uint32 CanNm_MsToCycles(uint32 ms)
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

static void CanNm_ComNetworkMode(uint8 channel)
{
    if ((CanNm_ChannelMap[channel].valid != FALSE) &&
        (CanNm_ChannelMap[channel].comChannel < 2U)) {
        ComM_Nm_NetworkMode(CanNm_ChannelMap[channel].comChannel);
        CanNm_ComActive[channel] = TRUE;
    }
}

static void CanNm_ComPrepareBusSleep(uint8 channel)
{
    if ((CanNm_ChannelMap[channel].valid != FALSE) &&
        (CanNm_ChannelMap[channel].comChannel < 2U)) {
        ComM_Nm_PrepareBusSleepMode(CanNm_ChannelMap[channel].comChannel);
        CanNm_ComActive[channel] = TRUE;
    }
}

static void CanNm_ComBusSleep(uint8 channel)
{
    if ((CanNm_ChannelMap[channel].valid != FALSE) &&
        (CanNm_ChannelMap[channel].comChannel < 2U)) {
        ComM_Nm_BusSleepMode(CanNm_ChannelMap[channel].comChannel);
        CanNm_ComActive[channel] = FALSE;
    }
}

static void CanNm_BuildPdu(uint8 channel)
{
    CanNm_ChannelType *nm = &CanNm_Channels[channel];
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
        control |= CANNM_CTRL_REPEAT_MSG_REQ;
    }
    if (nm->networkRequested == TRUE) {
        control |= CANNM_CTRL_NM_DATA_BIT;
    }
    if ((nm->state == CANNM_STATE_READY_SLEEP) ||
        (nm->state == CANNM_STATE_READY_BUS_SLEEP) ||
        (nm->state == CANNM_STATE_PREPARE_BUS_SLEEP)) {
        control |= CANNM_CTRL_READY_SLEEP_BIT;
    }
    if (nm->wakeUpBit == TRUE) {
        control |= CANNM_CTRL_WAKEUP_BIT;
    }
    nm->pdu[0] = control;
    nm->pdu[1] = nm->nodeId;
    for (i = 0U; i < CANNM_USER_DATA_LENGTH; ++i) {
        nm->pdu[2U + i] = nm->userData[i];
    }
    nm->pdu[CANNM_PN_OFFSET] = (uint8)(txPnc >> 24U);
    nm->pdu[CANNM_PN_OFFSET + 1U] = (uint8)((txPnc >> 16U) & 0xFFU);
    nm->pdu[CANNM_PN_OFFSET + 2U] = (uint8)((txPnc >> 8U) & 0xFFU);
    nm->pdu[CANNM_PN_OFFSET + 3U] = (uint8)(txPnc & 0xFFU);
}

static void CanNm_SendPdu(uint8 channel)
{
    CanNm_ChannelType *nm = &CanNm_Channels[channel];
    Std_ReturnType ret = E_NOT_OK;

    CanNm_BuildPdu(channel);
    if (CanNm_ChannelMap[channel].valid == FALSE) {
        nm->wakeUpBit = FALSE;
        return;
    }
    if ((CanNm_ChannelMap[channel].pduRId != (PduIdType)0xFFFFU) &&
        (PduR_IsInitialized() == TRUE)) {
        PduInfoType info;

        info.SduDataPtr = nm->pdu;
        info.SduMetaDataPtr = NULL_PTR;
        info.SduLength = CANNM_PDU_LENGTH;
        ret = PduR_Transmit(CanNm_ChannelMap[channel].pduRId, &info);
    }
    if ((ret != E_OK) &&
        (CanNm_ChannelMap[channel].canIfId != (PduIdType)0xFFFFU) &&
        (CanIf_IsInitialized() == TRUE)) {
        PduInfoType info;

        info.SduDataPtr = nm->pdu;
        info.SduMetaDataPtr = NULL_PTR;
        info.SduLength = CANNM_PDU_LENGTH;
        ret = CanIf_Transmit(CanNm_ChannelMap[channel].canIfId, &info);
    }
    if ((ret != E_OK) && (CanNm_ChannelMap[channel].valid != FALSE)) {
        ret = CanNm_Hal_Transmit(channel, nm->pdu, CANNM_PDU_LENGTH);
    }
    if (ret == E_OK) {
        ++CanNm_Statistics.TxFrames;
    }
    nm->wakeUpBit = FALSE;
}

static void CanNm_RecomputeNodes(uint8 channel)
{
    CanNm_ChannelType *nm = &CanNm_Channels[channel];
    uint8 i;
    uint8 onlineCount = 0U;
    uint8 readyCount = 0U;

    for (i = 0U; i < CANNM_MAX_NODES; ++i) {
        if ((nm->nodes[i].used == TRUE) && (nm->nodes[i].online == TRUE)) {
            ++onlineCount;
            if (nm->nodes[i].readySleep == TRUE) {
                ++readyCount;
            }
        }
    }
    nm->allNodesReady = ((onlineCount > 0U) && (readyCount == onlineCount))
                            ? TRUE : FALSE;
}

static void CanNm_AgeNodes(uint8 channel)
{
    CanNm_ChannelType *nm = &CanNm_Channels[channel];
    uint8 i;

    for (i = 0U; i < CANNM_MAX_NODES; ++i) {
        if ((nm->nodes[i].used == TRUE) && (nm->nodes[i].online == TRUE)) {
            if (nm->nodes[i].timer > 0UL) {
                --nm->nodes[i].timer;
            }
            if (nm->nodes[i].timer == 0UL) {
                nm->nodes[i].used = FALSE;
                nm->nodes[i].online = FALSE;
                nm->nodes[i].readySleep = FALSE;
            }
        }
    }
    CanNm_RecomputeNodes(channel);
}

static void CanNm_EnterNormal(uint8 channel, boolean fromWakeup)
{
    CanNm_ChannelType *nm = &CanNm_Channels[channel];

    nm->state = CANNM_STATE_NORMAL;
    nm->repeatCounter = 3U;
    nm->repeatTimer = 0UL;
    nm->cycleTimer = 0UL;
    nm->timeoutTimer = 0UL;
    nm->sleepTimer = 0UL;
    nm->nmPduReceived = FALSE;
    if (fromWakeup == TRUE) {
        nm->wakeUpBit = TRUE;
        ++CanNm_Statistics.Wakeups;
        CanNm_ComNetworkMode(channel);
    }
}

void CanNm_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < CANNM_NUM_CHANNELS; ++ch) {
        if (CanNm_ComActive[ch] == TRUE) {
            ComM_Nm_BusSleepMode(ch);
            CanNm_ComActive[ch] = FALSE;
        }
        CanNm_Channels[ch].state = CANNM_STATE_BUS_SLEEP;
        CanNm_Channels[ch].repeatTimer = 0UL;
        CanNm_Channels[ch].cycleTimer = 0UL;
        CanNm_Channels[ch].timeoutTimer = 0UL;
        CanNm_Channels[ch].sleepTimer = 0UL;
        CanNm_Channels[ch].networkRequested = FALSE;
        CanNm_Channels[ch].passiveWakeup = FALSE;
        CanNm_Channels[ch].nmPduReceived = FALSE;
        CanNm_Channels[ch].allNodesReady = FALSE;
        CanNm_Channels[ch].wakeUpBit = FALSE;
        CanNm_Channels[ch].repeatCounter = 0U;
        CanNm_Channels[ch].nodeId = (uint8)(0x40U + ch);
        CanNm_Channels[ch].pncVector = 0UL;
        CanNm_Channels[ch].pncFilter = 0xFFFFFFFFUL;
        for (i = 0U; i < CANNM_USER_DATA_LENGTH; ++i) {
            CanNm_Channels[ch].userData[i] = 0U;
        }
        for (i = 0U; i < CANNM_PDU_LENGTH; ++i) {
            CanNm_Channels[ch].pdu[i] = 0U;
        }
        for (i = 0U; i < CANNM_MAX_NODES; ++i) {
            CanNm_Channels[ch].nodes[i].used = FALSE;
            CanNm_Channels[ch].nodes[i].online = FALSE;
            CanNm_Channels[ch].nodes[i].readySleep = FALSE;
            CanNm_Channels[ch].nodes[i].timer = 0UL;
            CanNm_Channels[ch].nodes[i].nodeId = 0U;
        }
        CanNm_BuildPdu(ch);
        CanNm_ChannelMap[ch].comChannel = ch;
        CanNm_ChannelMap[ch].pduRId = (ch < 2U)
            ? (PduIdType)(18U + ch) : (PduIdType)0xFFFFU;
        CanNm_ChannelMap[ch].canIfId = (ch < 2U)
            ? (PduIdType)(2U + ch) : (PduIdType)0xFFFFU;
        CanNm_ChannelMap[ch].valid = (ch < 2U) ? TRUE : FALSE;
    }
    CanNm_Statistics.TxFrames = 0UL;
    CanNm_Statistics.RxFrames = 0UL;
    CanNm_Statistics.Wakeups = 0UL;
    CanNm_Statistics.Sleeps = 0UL;
    CanNm_Statistics.MessageTimeouts = 0UL;
    CanNm_Statistics.TxConfirmations = 0UL;
    CanNm_Initialized = TRUE;
}

void CanNm_MainFunction(void)
{
    uint8 ch;

    if (CanNm_Initialized == FALSE) {
        return;
    }
    for (ch = 0U; ch < CANNM_NUM_CHANNELS; ++ch) {
        CanNm_ChannelType *nm = &CanNm_Channels[ch];
        const uint32 repeatCycles = CanNm_MsToCycles(100UL);
        const uint32 cycleCycles = CanNm_MsToCycles(500UL);
        const uint32 timeoutCycles = CanNm_MsToCycles(2000UL);
        const uint32 readySleepCycles = CanNm_MsToCycles(1500UL);

        CanNm_AgeNodes(ch);
        switch (nm->state) {
        case CANNM_STATE_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                nm->passiveWakeup = FALSE;
                CanNm_EnterNormal(ch, TRUE);
            }
            break;

        case CANNM_STATE_NORMAL:
            if (nm->networkRequested == TRUE) {
                nm->timeoutTimer = 0UL;
                nm->nmPduReceived = FALSE;
            } else if (nm->allNodesReady == TRUE) {
                nm->state = CANNM_STATE_PREPARE_BUS_SLEEP;
                nm->sleepTimer = 0UL;
                nm->nmPduReceived = FALSE;
                break;
            } else if (nm->nmPduReceived == TRUE) {
                nm->nmPduReceived = FALSE;
                nm->timeoutTimer = 0UL;
            } else if (++nm->timeoutTimer >= timeoutCycles) {
                nm->state = CANNM_STATE_READY_SLEEP;
                nm->sleepTimer = 0UL;
                nm->nmPduReceived = FALSE;
                ++CanNm_Statistics.MessageTimeouts;
                break;
            } else {
                /* 保持 NORMAL。 */
            }
            if (nm->repeatCounter > 0U) {
                ++nm->repeatTimer;
                if (nm->repeatTimer >= repeatCycles) {
                    nm->repeatTimer = 0UL;
                    CanNm_SendPdu(ch);
                    --nm->repeatCounter;
                }
            } else {
                ++nm->cycleTimer;
                if (nm->cycleTimer >= cycleCycles) {
                    nm->cycleTimer = 0UL;
                    CanNm_SendPdu(ch);
                }
            }
            break;

        case CANNM_STATE_READY_SLEEP:
            ++nm->sleepTimer;
            if ((nm->networkRequested == TRUE) ||
                (nm->nmPduReceived == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                boolean fromPassive = nm->passiveWakeup;

                nm->passiveWakeup = FALSE;
                nm->nmPduReceived = FALSE;
                CanNm_EnterNormal(ch, fromPassive);
                if (fromPassive == FALSE) {
                    CanNm_ComNetworkMode(ch);
                }
            } else if (nm->sleepTimer >= readySleepCycles) {
                nm->state = CANNM_STATE_PREPARE_BUS_SLEEP;
                nm->sleepTimer = 0UL;
            } else {
                /* 保持 READY_SLEEP。 */
            }
            break;

        case CANNM_STATE_PREPARE_BUS_SLEEP:
            CanNm_ComPrepareBusSleep(ch);
            nm->state = CANNM_STATE_READY_BUS_SLEEP;
            nm->sleepTimer = 0UL;
            break;

        case CANNM_STATE_READY_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->nmPduReceived == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                boolean fromPassive = nm->passiveWakeup;

                nm->passiveWakeup = FALSE;
                nm->nmPduReceived = FALSE;
                CanNm_EnterNormal(ch, fromPassive);
                if (fromPassive == FALSE) {
                    CanNm_ComNetworkMode(ch);
                }
            } else {
                ++nm->sleepTimer;
                if (nm->sleepTimer >= readySleepCycles) {
                    uint8 i;

                    nm->state = CANNM_STATE_BUS_SLEEP;
                    nm->passiveWakeup = FALSE;
                    nm->wakeUpBit = FALSE;
                    nm->pncVector = 0UL;
                    nm->nmPduReceived = FALSE;
                    nm->allNodesReady = FALSE;
                    for (i = 0U; i < CANNM_MAX_NODES; ++i) {
                        nm->nodes[i].used = FALSE;
                        nm->nodes[i].online = FALSE;
                        nm->nodes[i].readySleep = FALSE;
                        nm->nodes[i].timer = 0UL;
                    }
                    ++CanNm_Statistics.Sleeps;
                    CanNm_ComBusSleep(ch);
                }
            }
            break;

        default:
            nm->state = CANNM_STATE_BUS_SLEEP;
            break;
        }
    }
}

Std_ReturnType CanNm_NetworkRequest(uint8 channel)
{
    if ((channel >= CANNM_NUM_CHANNELS) || (CanNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    CanNm_Channels[channel].networkRequested = TRUE;
    return E_OK;
}

Std_ReturnType CanNm_NetworkRelease(uint8 channel)
{
    if ((channel >= CANNM_NUM_CHANNELS) || (CanNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    CanNm_Channels[channel].networkRequested = FALSE;
    return E_OK;
}

Std_ReturnType CanNm_PassiveStartUp(uint8 channel)
{
    if ((channel >= CANNM_NUM_CHANNELS) || (CanNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (CanNm_Channels[channel].state != CANNM_STATE_NORMAL) {
        CanNm_Channels[channel].passiveWakeup = TRUE;
    }
    return E_OK;
}

uint8 CanNm_GetState(uint8 channel)
{
    if ((channel >= CANNM_NUM_CHANNELS) || (CanNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return CANNM_STATE_BUS_SLEEP;
    }
    return CanNm_Channels[channel].state;
}

Std_ReturnType CanNm_SetNodeId(uint8 channel, uint8 NodeId)
{
    if ((channel >= CANNM_NUM_CHANNELS) || (CanNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    CanNm_Channels[channel].nodeId = NodeId;
    return E_OK;
}

uint8 CanNm_GetNodeId(uint8 channel)
{
    if ((channel >= CANNM_NUM_CHANNELS) || (CanNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return 0U;
    }
    return CanNm_Channels[channel].nodeId;
}

Std_ReturnType CanNm_GetPduData(uint8 channel, uint8 *data, uint8 *length)
{
    uint8 i;

    if ((CanNm_Initialized == FALSE) || (channel >= CANNM_NUM_CHANNELS) ||
        (data == NULL_PTR) || (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    CanNm_BuildPdu(channel);
    for (i = 0U; i < CANNM_PDU_LENGTH; ++i) {
        data[i] = CanNm_Channels[channel].pdu[i];
    }
    *length = CANNM_PDU_LENGTH;
    return E_OK;
}

Std_ReturnType CanNm_SetUserData(uint8 channel, const uint8 *data, uint8 length)
{
    uint8 i;

    if ((CanNm_Initialized == FALSE) || (channel >= CANNM_NUM_CHANNELS) ||
        (data == NULL_PTR) || (length > CANNM_USER_DATA_LENGTH)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        CanNm_Channels[channel].userData[i] = data[i];
    }
    return E_OK;
}

void CanNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % CANNM_NUM_CHANNELS);
    CanNm_ChannelType *nm;
    uint8 i;
    uint8 nodeIdx = CANNM_MAX_NODES;

    if ((CanNm_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < 2U)) {
        return;
    }
    nm = &CanNm_Channels[channel];
    for (i = 0U; (i < PduInfoPtr->SduLength) && (i < CANNM_PDU_LENGTH); ++i) {
        nm->pdu[i] = PduInfoPtr->SduDataPtr[i];
    }
    nm->nmPduReceived = TRUE;
    nm->timeoutTimer = 0UL;
    ++CanNm_Statistics.RxFrames;

    if (PduInfoPtr->SduLength >= CANNM_PDU_LENGTH) {
        uint32 pnc = ((uint32)nm->pdu[CANNM_PN_OFFSET] << 24U) |
                     ((uint32)nm->pdu[CANNM_PN_OFFSET + 1U] << 16U) |
                     ((uint32)nm->pdu[CANNM_PN_OFFSET + 2U] << 8U) |
                     (uint32)nm->pdu[CANNM_PN_OFFSET + 3U];
        nm->pncVector = pnc & nm->pncFilter;
        if (Pnc_IsInitialized() == TRUE) {
            (void)Pnc_ParseRxPnValue(channel, nm->pncVector);
        }
    }

    for (i = 0U; i < CANNM_MAX_NODES; ++i) {
        if ((nm->nodes[i].used == TRUE) &&
            (nm->nodes[i].nodeId == nm->pdu[1])) {
            nodeIdx = i;
            break;
        }
        if ((nm->nodes[i].used == FALSE) && (nodeIdx == CANNM_MAX_NODES)) {
            nodeIdx = i;
        }
    }
    if (nodeIdx < CANNM_MAX_NODES) {
        nm->nodes[nodeIdx].used = TRUE;
        nm->nodes[nodeIdx].nodeId = nm->pdu[1];
        nm->nodes[nodeIdx].online = TRUE;
        nm->nodes[nodeIdx].readySleep =
            ((nm->pdu[0] & CANNM_CTRL_READY_SLEEP_BIT) != 0U) ? TRUE : FALSE;
        nm->nodes[nodeIdx].timer = CanNm_MsToCycles(2000UL);
        CanNm_RecomputeNodes(channel);
    }

    if (nm->state == CANNM_STATE_BUS_SLEEP) {
        CanNm_EnterNormal(channel, TRUE);
    }
}

void CanNm_TxConfirmation(PduIdType TxPduId)
{
    (void)TxPduId;
    if (CanNm_Initialized != FALSE) {
        ++CanNm_Statistics.TxConfirmations;
    }
}

Std_ReturnType CanNm_SetChannelMapping(uint8 channel, uint8 comChannel,
                                       PduIdType pduRId, PduIdType canIfId)
{
    if ((CanNm_Initialized == FALSE) ||
        (channel >= CANNM_NUM_CHANNELS) || (comChannel >= 2U) ||
        (pduRId == (PduIdType)0xFFFFU) || (canIfId == (PduIdType)0xFFFFU)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_SET_MODE,
                       (channel >= CANNM_NUM_CHANNELS) ? BSW_E_PARAM_ID
                                                       : BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    CanNm_ChannelMap[channel].comChannel = comChannel;
    CanNm_ChannelMap[channel].pduRId = pduRId;
    CanNm_ChannelMap[channel].canIfId = canIfId;
    CanNm_ChannelMap[channel].valid = TRUE;
    return E_OK;
}

Std_ReturnType CanNm_GetChannelMapping(uint8 channel, uint8 *comChannel,
                                       PduIdType *pduRId, PduIdType *canIfId,
                                       boolean *valid)
{
    if ((channel >= CANNM_NUM_CHANNELS) ||
        (CanNm_Initialized == FALSE) || (comChannel == NULL_PTR) ||
        (pduRId == NULL_PTR) || (canIfId == NULL_PTR) ||
        (valid == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_GET_MODE,
                       (CanNm_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                    : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *comChannel = CanNm_ChannelMap[channel].comChannel;
    *pduRId = CanNm_ChannelMap[channel].pduRId;
    *canIfId = CanNm_ChannelMap[channel].canIfId;
    *valid = CanNm_ChannelMap[channel].valid;
    return E_OK;
}

uint32 CanNm_GetPncVector(uint8 channel)
{
    if ((channel >= CANNM_NUM_CHANNELS) || (CanNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return 0UL;
    }
    return CanNm_Channels[channel].pncVector;
}

Std_ReturnType CanNm_SetPncFilterMask(uint8 channel, uint32 mask)
{
    if ((channel >= CANNM_NUM_CHANNELS) || (CanNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    CanNm_Channels[channel].pncFilter = mask;
    return E_OK;
}

boolean CanNm_IsNodeOnline(uint8 channel, uint8 NodeId)
{
    uint8 i;

    if ((channel >= CANNM_NUM_CHANNELS) || (CanNm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return FALSE;
    }
    for (i = 0U; i < CANNM_MAX_NODES; ++i) {
        if ((CanNm_Channels[channel].nodes[i].used == TRUE) &&
            (CanNm_Channels[channel].nodes[i].nodeId == NodeId) &&
            (CanNm_Channels[channel].nodes[i].online == TRUE)) {
            return TRUE;
        }
    }
    return FALSE;
}

Std_ReturnType CanNm_GetStatistics(CanNm_StatisticsType *stats)
{
    if ((CanNm_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_GET_MODE,
                       (CanNm_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                    : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = CanNm_Statistics;
    return E_OK;
}

void CanNm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CANNM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
