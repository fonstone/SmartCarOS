/**
 * @file    Nm.c
 * @brief   Nm 实现：静态通道配置 + 五态状态机 + 重复报文 + 节点监控 + PNC 向量。
 */

#include "Nm.h"
#include "ComM.h"
#include "Pnc.h"
#include "Det.h"

#define NM_CTRL_REPEAT_MSG_REQ      ((uint8)0x01U)
#define NM_CTRL_NM_DATA_BIT         ((uint8)0x02U)
#define NM_CTRL_READY_SLEEP_BIT     ((uint8)0x04U)
#define NM_CTRL_WAKEUP_BIT          ((uint8)0x08U)

typedef struct Nm_ChannelStateType_tag {
    Nm_ChannelCtrlType ctrl;
} Nm_ChannelStateType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const Nm_ChannelConfigType Nm_ChannelConfig[NM_MAX_CHANNEL_NUM] = {
    { 0U, 0x40U, 500UL, 100UL, 3U, 2000UL, 1500UL, 1000UL,
      FALSE, TRUE, NM_PN_VECTOR_LENGTH, 20U, 0U },
    { 1U, 0x41U, 500UL, 100UL, 3U, 2000UL, 1500UL, 1000UL,
      FALSE, TRUE, NM_PN_VECTOR_LENGTH, 21U, 1U },
    { 2U, 0x42U, 500UL, 100UL, 3U, 2000UL, 1500UL, 1000UL,
      FALSE, TRUE, NM_PN_VECTOR_LENGTH, 22U, 2U },
    { 3U, 0x43U, 500UL, 100UL, 3U, 2000UL, 1500UL, 1000UL,
      FALSE, TRUE, NM_PN_VECTOR_LENGTH, 23U, 3U }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Nm_ChannelStateType Nm_Channels[NM_MAX_CHANNEL_NUM];
static Nm_StatisticsType Nm_Statistics;
static boolean Nm_ComActive[NM_MAX_CHANNEL_NUM];
static boolean Nm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define NM_WEAK     __attribute__((weak))
#else
#define NM_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

NM_WEAK Std_ReturnType Nm_Hal_Transmit(uint8 channel, const uint8 *data,
                                       uint16 length)
{
    (void)channel;
    (void)data;
    (void)length;
    return E_OK;
}

static uint32 Nm_MsToCycles(uint32 ms)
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

static void Nm_ComNetworkMode(uint8 channel)
{
    ComM_Nm_NetworkMode(channel);
    Nm_ComActive[channel] = TRUE;
}

static void Nm_ComPrepareBusSleep(uint8 channel)
{
    ComM_Nm_PrepareBusSleepMode(channel);
    Nm_ComActive[channel] = TRUE;
}

static void Nm_ComBusSleep(uint8 channel)
{
    ComM_Nm_BusSleepMode(channel);
    Nm_ComActive[channel] = FALSE;
}

static uint8 Nm_ChannelOfRxPdu(PduIdType RxPduId)
{
    uint8 ch;

    for (ch = 0U; ch < NM_MAX_CHANNEL_NUM; ++ch) {
        if (Nm_ChannelConfig[ch].rxPduId == RxPduId) {
            return ch;
        }
    }
    return (uint8)(RxPduId % NM_NUM_CHANNELS);
}

static void Nm_SetState(uint8 channel, Nm_StateType state)
{
    if (Nm_Channels[channel].ctrl.state != state) {
        Nm_Channels[channel].ctrl.state = state;
        ++Nm_Statistics.StateChanges;
    }
}

/**
 * @brief  构造当前发送 PDU（控制字节 + 节点ID + 用户数据 + PN 向量）。
 */
static void Nm_BuildPdu(uint8 channel)
{
    Nm_ChannelCtrlType *ctrl = &Nm_Channels[channel].ctrl;
    const Nm_ChannelConfigType *cfg = &Nm_ChannelConfig[channel];
    uint8 control = 0U;
    uint8 i;
    uint32 txPnc = ctrl->pncVector;

    if (Pnc_IsInitialized() == TRUE) {
        uint32 localPnc = 0UL;

        if (Pnc_CalcTxPnValue(channel, &localPnc) == E_OK) {
            txPnc |= localPnc;
        }
    }
    if (ctrl->repeatCounter > 0U) {
        control |= NM_CTRL_REPEAT_MSG_REQ;
    }
    if (ctrl->networkRequest == TRUE) {
        control |= NM_CTRL_NM_DATA_BIT;
    }
    if ((ctrl->state == NM_STATE_READY_SLEEP) ||
        (ctrl->state == NM_STATE_READY_BUS_SLEEP) ||
        (ctrl->state == NM_STATE_PREPARE_BUS_SLEEP)) {
        control |= NM_CTRL_READY_SLEEP_BIT;
    }
    if (ctrl->wakeUpBit == TRUE) {
        control |= NM_CTRL_WAKEUP_BIT;
    }
    ctrl->txPduBuf[0] = control;
    ctrl->txPduBuf[1] = ctrl->nodeId;
    for (i = 0U; i < NM_USER_DATA_LENGTH; ++i) {
        ctrl->txPduBuf[2U + i] = ctrl->userData[i];
    }
    if (cfg->pnSupport == TRUE) {
        ctrl->txPduBuf[NM_PN_OFFSET] = (uint8)(txPnc >> 24U);
        ctrl->txPduBuf[NM_PN_OFFSET + 1U] =
            (uint8)((txPnc >> 16U) & 0xFFU);
        ctrl->txPduBuf[NM_PN_OFFSET + 2U] =
            (uint8)((txPnc >> 8U) & 0xFFU);
        ctrl->txPduBuf[NM_PN_OFFSET + 3U] = (uint8)(txPnc & 0xFFU);
    } else {
        for (i = NM_PN_OFFSET; i < NM_PDU_LENGTH; ++i) {
            ctrl->txPduBuf[i] = 0U;
        }
    }
}

static void Nm_SendPdu(uint8 channel)
{
    Nm_ChannelCtrlType *ctrl = &Nm_Channels[channel].ctrl;

    Nm_BuildPdu(channel);
    if (Nm_Hal_Transmit(channel, ctrl->txPduBuf, NM_PDU_LENGTH) == E_OK) {
        ++Nm_Statistics.TxFrames;
    }
    ctrl->wakeUpBit = FALSE;
}

static void Nm_RecomputeNodesReady(uint8 channel)
{
    Nm_ChannelCtrlType *ctrl = &Nm_Channels[channel].ctrl;
    uint8 i;
    uint8 onlineCount = 0U;
    uint8 readyCount = 0U;

    for (i = 0U; i < NM_MAX_NODES; ++i) {
        if ((ctrl->nodes[i].used == TRUE) &&
            (ctrl->nodes[i].online == TRUE)) {
            ++onlineCount;
            if (ctrl->nodes[i].readySleep == TRUE) {
                ++readyCount;
            }
        }
    }
    ctrl->allNodesReady = ((onlineCount > 0U) &&
                           (readyCount == onlineCount)) ? TRUE : FALSE;
}

static void Nm_AgeNodes(uint8 channel)
{
    Nm_ChannelCtrlType *ctrl = &Nm_Channels[channel].ctrl;
    uint8 i;

    for (i = 0U; i < NM_MAX_NODES; ++i) {
        if ((ctrl->nodes[i].used == TRUE) &&
            (ctrl->nodes[i].online == TRUE)) {
            if (ctrl->nodes[i].timer > 0UL) {
                --ctrl->nodes[i].timer;
            }
            if (ctrl->nodes[i].timer == 0UL) {
                ctrl->nodes[i].used = FALSE;
                ctrl->nodes[i].online = FALSE;
                ctrl->nodes[i].readySleep = FALSE;
            }
        }
    }
    Nm_RecomputeNodesReady(channel);
}

static void Nm_EnterNormal(uint8 channel, boolean fromWakeup)
{
    Nm_ChannelCtrlType *ctrl = &Nm_Channels[channel].ctrl;
    const Nm_ChannelConfigType *cfg = &Nm_ChannelConfig[channel];

    Nm_SetState(channel, NM_STATE_NORMAL);
    ctrl->repeatCounter = cfg->repeatMessageNum;
    ctrl->repeatTimer = 0UL;
    ctrl->cycleTimer = 0UL;
    ctrl->messageTimeoutTimer = 0UL;
    ctrl->readySleepTimer = 0UL;
    ctrl->nmPduReceived = FALSE;
    if (fromWakeup == TRUE) {
        ctrl->wakeUpBit = TRUE;
        ++Nm_Statistics.Wakeups;
        Nm_ComNetworkMode(channel);
    }
}

void Nm_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < NM_MAX_CHANNEL_NUM; ++ch) {
        Nm_ChannelCtrlType *ctrl = &Nm_Channels[ch].ctrl;
        const Nm_ChannelConfigType *cfg = &Nm_ChannelConfig[ch];

        if (Nm_ComActive[ch] == TRUE) {
            ComM_Nm_BusSleepMode(ch);
            Nm_ComActive[ch] = FALSE;
        }
        ctrl->state = NM_STATE_BUS_SLEEP;
        ctrl->networkRequest = FALSE;
        ctrl->passiveWakeup = FALSE;
        ctrl->nmPduReceived = FALSE;
        ctrl->allNodesReady = FALSE;
        ctrl->wakeUpBit = FALSE;
        ctrl->cycleTimer = 0UL;
        ctrl->repeatTimer = 0UL;
        ctrl->messageTimeoutTimer = 0UL;
        ctrl->readySleepTimer = 0UL;
        ctrl->repeatCounter = 0U;
        ctrl->nodeId = cfg->nodeId;
        ctrl->pncVector = 0UL;
        ctrl->pncFilter = 0xFFFFFFFFUL;
        for (i = 0U; i < NM_USER_DATA_LENGTH; ++i) {
            ctrl->userData[i] = 0U;
        }
        for (i = 0U; i < NM_MAX_PDU_LEN; ++i) {
            ctrl->txPduBuf[i] = 0U;
            ctrl->rxPduBuf[i] = 0U;
        }
        for (i = 0U; i < NM_MAX_NODES; ++i) {
            ctrl->nodes[i].used = FALSE;
            ctrl->nodes[i].online = FALSE;
            ctrl->nodes[i].readySleep = FALSE;
            ctrl->nodes[i].timer = 0UL;
            ctrl->nodes[i].nodeId = 0U;
        }
        Nm_BuildPdu(ch);
    }
    Nm_Statistics.TxFrames = 0UL;
    Nm_Statistics.RxFrames = 0UL;
    Nm_Statistics.Wakeups = 0UL;
    Nm_Statistics.Sleeps = 0UL;
    Nm_Statistics.MessageTimeouts = 0UL;
    Nm_Statistics.StateChanges = 0UL;
    Nm_Statistics.PncRxCount = 0UL;
    Nm_Initialized = TRUE;
}

void Nm_MainFunctionChannel(uint8 ChannelIdx)
{
    Nm_ChannelCtrlType *ctrl;
    const Nm_ChannelConfigType *cfg;
    uint32 repeatCycles;
    uint32 cycleCycles;
    uint32 timeoutCycles;
    uint32 readySleepCycles;
    uint8 i;

    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_MAX_CHANNEL_NUM)) {
        return;
    }
    ctrl = &Nm_Channels[ChannelIdx].ctrl;
    cfg = &Nm_ChannelConfig[ChannelIdx];
    repeatCycles = Nm_MsToCycles(cfg->repeatTimeMs);
    cycleCycles = Nm_MsToCycles(cfg->cycleTimeMs);
    timeoutCycles = Nm_MsToCycles(cfg->messageTimeoutMs);
    readySleepCycles = Nm_MsToCycles(cfg->readySleepTimeMs);
    if (repeatCycles == 0UL) {
        repeatCycles = 1UL;
    }
    if (cycleCycles == 0UL) {
        cycleCycles = 1UL;
    }

    Nm_AgeNodes(ChannelIdx);

    switch (ctrl->state) {
    case NM_STATE_BUS_SLEEP:
        if ((ctrl->networkRequest == TRUE) ||
            (ctrl->passiveWakeup == TRUE)) {
            ctrl->passiveWakeup = FALSE;
            Nm_EnterNormal(ChannelIdx, TRUE);
        }
        break;

    case NM_STATE_NORMAL:
        ++ctrl->messageTimeoutTimer;
        if (ctrl->messageTimeoutTimer >= timeoutCycles) {
            Nm_SetState(ChannelIdx, NM_STATE_READY_SLEEP);
            ctrl->readySleepTimer = 0UL;
            ctrl->nmPduReceived = FALSE;
            ++Nm_Statistics.MessageTimeouts;
            break;
        }
        if ((cfg->fastSleepEnable == TRUE) &&
            (ctrl->allNodesReady == TRUE) &&
            (ctrl->networkRequest == FALSE)) {
            Nm_SetState(ChannelIdx, NM_STATE_PREPARE_BUS_SLEEP);
            ctrl->readySleepTimer = 0UL;
            ctrl->nmPduReceived = FALSE;
            break;
        }
        if (ctrl->networkRequest == FALSE) {
            Nm_SetState(ChannelIdx, NM_STATE_READY_SLEEP);
            ctrl->readySleepTimer = 0UL;
            ctrl->nmPduReceived = FALSE;
            break;
        }
        if (ctrl->repeatCounter > 0U) {
            ++ctrl->repeatTimer;
            if (ctrl->repeatTimer >= repeatCycles) {
                ctrl->repeatTimer = 0UL;
                Nm_SendPdu(ChannelIdx);
                --ctrl->repeatCounter;
            }
        } else {
            ++ctrl->cycleTimer;
            if (ctrl->cycleTimer >= cycleCycles) {
                ctrl->cycleTimer = 0UL;
                Nm_SendPdu(ChannelIdx);
            }
        }
        break;

    case NM_STATE_READY_SLEEP:
        ++ctrl->readySleepTimer;
        if ((ctrl->networkRequest == TRUE) ||
            (ctrl->nmPduReceived == TRUE) ||
            (ctrl->passiveWakeup == TRUE)) {
            boolean fromPassive = ctrl->passiveWakeup;

            ctrl->passiveWakeup = FALSE;
            ctrl->nmPduReceived = FALSE;
            Nm_EnterNormal(ChannelIdx, fromPassive);
            if (fromPassive == FALSE) {
                Nm_ComNetworkMode(ChannelIdx);
            }
        } else if (ctrl->readySleepTimer >= readySleepCycles) {
            Nm_SetState(ChannelIdx, NM_STATE_PREPARE_BUS_SLEEP);
            ctrl->readySleepTimer = 0UL;
        } else {
            /* 保持 READY_SLEEP。 */
        }
        break;

    case NM_STATE_PREPARE_BUS_SLEEP:
        Nm_ComPrepareBusSleep(ChannelIdx);
        Nm_SetState(ChannelIdx, NM_STATE_READY_BUS_SLEEP);
        ctrl->readySleepTimer = 0UL;
        break;

    case NM_STATE_READY_BUS_SLEEP:
        if ((ctrl->networkRequest == TRUE) ||
            (ctrl->nmPduReceived == TRUE) ||
            (ctrl->passiveWakeup == TRUE)) {
            boolean fromPassive = ctrl->passiveWakeup;

            ctrl->passiveWakeup = FALSE;
            ctrl->nmPduReceived = FALSE;
            Nm_EnterNormal(ChannelIdx, fromPassive);
            if (fromPassive == FALSE) {
                Nm_ComNetworkMode(ChannelIdx);
            }
        } else {
            ++ctrl->readySleepTimer;
            if (ctrl->readySleepTimer >= readySleepCycles) {
                Nm_SetState(ChannelIdx, NM_STATE_BUS_SLEEP);
                ctrl->passiveWakeup = FALSE;
                ctrl->wakeUpBit = FALSE;
                ctrl->pncVector = 0UL;
                ctrl->nmPduReceived = FALSE;
                ctrl->allNodesReady = FALSE;
                for (i = 0U; i < NM_MAX_NODES; ++i) {
                    ctrl->nodes[i].used = FALSE;
                    ctrl->nodes[i].online = FALSE;
                    ctrl->nodes[i].readySleep = FALSE;
                    ctrl->nodes[i].timer = 0UL;
                }
                ++Nm_Statistics.Sleeps;
                Nm_ComBusSleep(ChannelIdx);
            }
        }
        break;

    default:
        ctrl->state = NM_STATE_BUS_SLEEP;
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_MAIN_FUNCTION,
                       BSW_E_INTERNAL);
        break;
    }
}

void Nm_MainFunction(void)
{
    uint8 ch;

    if (Nm_Initialized == FALSE) {
        return;
    }
    for (ch = 0U; ch < NM_MAX_CHANNEL_NUM; ++ch) {
        Nm_MainFunctionChannel(ch);
    }
}

Std_ReturnType Nm_NetworkRequest(uint8 ChannelIdx)
{
    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Nm_Channels[ChannelIdx].ctrl.networkRequest = TRUE;
    return E_OK;
}

Std_ReturnType Nm_NetworkRelease(uint8 ChannelIdx)
{
    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Nm_Channels[ChannelIdx].ctrl.networkRequest = FALSE;
    return E_OK;
}

Std_ReturnType Nm_PassiveStartUp(uint8 ChannelIdx)
{
    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (Nm_Channels[ChannelIdx].ctrl.state != NM_STATE_NORMAL) {
        Nm_Channels[ChannelIdx].ctrl.passiveWakeup = TRUE;
    }
    return E_OK;
}

uint8 Nm_GetState(uint8 ChannelIdx)
{
    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return NM_STATE_BUS_SLEEP;
    }
    return Nm_Channels[ChannelIdx].ctrl.state;
}

Std_ReturnType Nm_SetNodeAddress(uint8 ChannelIdx, uint8 NodeId)
{
    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Nm_Channels[ChannelIdx].ctrl.nodeId = NodeId;
    return E_OK;
}

uint8 Nm_GetNodeAddress(uint8 ChannelIdx)
{
    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return 0U;
    }
    return Nm_Channels[ChannelIdx].ctrl.nodeId;
}

void Nm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel;
    Nm_ChannelCtrlType *ctrl;
    const Nm_ChannelConfigType *cfg;
    uint8 i;
    uint8 nodeIdx = NM_MAX_NODES;
    uint8 rxLen;

    if ((Nm_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < 2U)) {
        return;
    }
    channel = Nm_ChannelOfRxPdu(RxPduId);
    if (channel >= NM_MAX_CHANNEL_NUM) {
        return;
    }
    ctrl = &Nm_Channels[channel].ctrl;
    cfg = &Nm_ChannelConfig[channel];
    rxLen = (PduInfoPtr->SduLength > NM_MAX_PDU_LEN)
                ? NM_MAX_PDU_LEN : (uint8)PduInfoPtr->SduLength;
    for (i = 0U; i < rxLen; ++i) {
        ctrl->rxPduBuf[i] = PduInfoPtr->SduDataPtr[i];
    }
    ctrl->nmPduReceived = TRUE;
    ctrl->messageTimeoutTimer = 0UL;
    ++Nm_Statistics.RxFrames;

    if ((cfg->pnSupport == TRUE) && (cfg->pnVectorLen > 0U) &&
        (cfg->pnVectorLen <= NM_PN_VECTOR_LENGTH) &&
        (PduInfoPtr->SduLength >= (uint16)(NM_PN_OFFSET +
                                           cfg->pnVectorLen))) {
        uint32 pnc = 0UL;

        for (i = 0U; i < cfg->pnVectorLen; ++i) {
            pnc = (pnc << 8U) |
                  (uint32)PduInfoPtr->SduDataPtr[NM_PN_OFFSET + i];
        }
        ctrl->pncVector = pnc & ctrl->pncFilter;
        ++Nm_Statistics.PncRxCount;
        if (Pnc_IsInitialized() == TRUE) {
            (void)Pnc_ParseRxPnValue(channel, ctrl->pncVector);
        }
    }
    /* 更新节点在线/ReadySleep 状态。 */
    for (i = 0U; i < NM_MAX_NODES; ++i) {
        if ((ctrl->nodes[i].used == TRUE) &&
            (ctrl->nodes[i].nodeId == ctrl->rxPduBuf[1])) {
            nodeIdx = i;
            break;
        }
        if ((ctrl->nodes[i].used == FALSE) && (nodeIdx == NM_MAX_NODES)) {
            nodeIdx = i;
        }
    }
    if (nodeIdx < NM_MAX_NODES) {
        ctrl->nodes[nodeIdx].used = TRUE;
        ctrl->nodes[nodeIdx].nodeId = ctrl->rxPduBuf[1];
        ctrl->nodes[nodeIdx].online = TRUE;
        ctrl->nodes[nodeIdx].readySleep =
            ((ctrl->rxPduBuf[0] & NM_CTRL_READY_SLEEP_BIT) != 0U) ? TRUE
                                                                  : FALSE;
        ctrl->nodes[nodeIdx].timer =
            Nm_MsToCycles(cfg->messageTimeoutMs);
        Nm_RecomputeNodesReady(channel);
    }

    if (ctrl->state == NM_STATE_BUS_SLEEP) {
        ctrl->passiveWakeup = TRUE;
    } else if ((ctrl->state == NM_STATE_READY_SLEEP) ||
               (ctrl->state == NM_STATE_READY_BUS_SLEEP)) {
        /* 主函数下一周期根据 nmPduReceived 回到 NORMAL。 */
    } else {
        /* NORMAL 保持。 */
    }
}

void Nm_TxConfirmation(PduIdType TxPduId)
{
    (void)TxPduId;
}

Std_ReturnType Nm_GetPduData(uint8 ChannelIdx, uint8 *data, uint8 *length)
{
    uint8 i;

    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((data == NULL_PTR) || (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    Nm_BuildPdu(ChannelIdx);
    for (i = 0U; i < NM_PDU_LENGTH; ++i) {
        data[i] = Nm_Channels[ChannelIdx].ctrl.txPduBuf[i];
    }
    *length = NM_PDU_LENGTH;
    return E_OK;
}

Std_ReturnType Nm_SetUserData(uint8 ChannelIdx, const uint8 *data,
                              uint8 length)
{
    uint8 i;

    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (length > NM_USER_DATA_LENGTH) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        Nm_Channels[ChannelIdx].ctrl.userData[i] = data[i];
    }
    return E_OK;
}

uint32 Nm_GetPncVector(uint8 ChannelIdx)
{
    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return 0UL;
    }
    return Nm_Channels[ChannelIdx].ctrl.pncVector;
}

Std_ReturnType Nm_SetPncFilterMask(uint8 ChannelIdx, uint32 mask)
{
    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Nm_Channels[ChannelIdx].ctrl.pncFilter = mask;
    return E_OK;
}

boolean Nm_IsNodeOnline(uint8 ChannelIdx, uint8 NodeId)
{
    uint8 i;

    if ((Nm_Initialized == FALSE) || (ChannelIdx >= NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return FALSE;
    }
    for (i = 0U; i < NM_MAX_NODES; ++i) {
        if ((Nm_Channels[ChannelIdx].ctrl.nodes[i].used == TRUE) &&
            (Nm_Channels[ChannelIdx].ctrl.nodes[i].nodeId == NodeId) &&
            (Nm_Channels[ChannelIdx].ctrl.nodes[i].online == TRUE)) {
            return TRUE;
        }
    }
    return FALSE;
}

Std_ReturnType Nm_GetStatistics(Nm_StatisticsType *stats)
{
    if ((Nm_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_NM, BSW_API_GET_MODE,
                       (Nm_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                  : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = Nm_Statistics;
    return E_OK;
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
