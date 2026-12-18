/**
 * @file    LinNm.c
 * @brief   LinNm 实现：主从角色 + 标准控制字节 + 重复报文/超时 + PN 向量。
 */

#include "LinNm.h"
#include "LinIf.h"
#include "ComM.h"
#include "Pnc.h"
#include "Det.h"

typedef struct LinNm_ChannelType_tag {
    LinNm_StateType state;
    LinNm_RoleType role;
    uint32          repeatTimer;
    uint32          cycleTimer;
    uint32          timeoutTimer;
    uint32          sleepTimer;
    boolean         networkRequested;
    boolean         passiveWakeup;
    boolean         nmPduReceived;
    boolean         txPending;
    boolean         wakeUpBit;
    uint8           repeatCounter;
    uint8           nodeId;
    uint32          pncVector;
    uint32          pncFilter;
    uint8           userData[LINNM_USER_DATA_LENGTH];
    uint8           pdu[LINNM_NM_PDU_LENGTH];
} LinNm_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static LinNm_ChannelType LinNm_Channels[LINNM_NUM_CHANNELS];
static LinNm_StatisticsType LinNm_Statistics;
static ComM_ModeType LinNm_ComMode;
static boolean LinNm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define LINNM_WEAK  __attribute__((weak))
#else
#define LINNM_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

LINNM_WEAK Std_ReturnType LinNm_Hal_Transmit(uint8 channel, const uint8 *data,
                                             uint16 length)
{
    (void)channel;
    (void)data;
    (void)length;
    return E_OK;
}

static uint32 LinNm_MsToCycles(uint32 ms)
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

static ComM_ModeType LinNm_ChannelRequestedMode(const LinNm_ChannelType *nm)
{
    if ((nm->state == LINNM_STATE_NORMAL) ||
        (nm->state == LINNM_STATE_READY_SLEEP)) {
        return COMM_FULL_COMMUNICATION;
    }
    if ((nm->state == LINNM_STATE_PREPARE_BUS_SLEEP) ||
        (nm->state == LINNM_STATE_READY_BUS_SLEEP)) {
        return COMM_SILENT_COMMUNICATION;
    }
    return COMM_NO_COMMUNICATION;
}

static void LinNm_SyncComMode(void)
{
    ComM_ModeType mode = COMM_NO_COMMUNICATION;
    uint8 ch;

    for (ch = 0U; ch < LINNM_NUM_CHANNELS; ++ch) {
        ComM_ModeType chMode =
            LinNm_ChannelRequestedMode(&LinNm_Channels[ch]);
        if (chMode > mode) {
            mode = chMode;
        }
    }
    if (mode != LinNm_ComMode) {
        if (mode == COMM_FULL_COMMUNICATION) {
            ComM_Nm_NetworkMode(LINNM_COMM_CHANNEL);
        } else if (mode == COMM_SILENT_COMMUNICATION) {
            ComM_Nm_PrepareBusSleepMode(LINNM_COMM_CHANNEL);
        } else {
            ComM_Nm_BusSleepMode(LINNM_COMM_CHANNEL);
        }
        LinNm_ComMode = mode;
    }
}

static void LinNm_BuildPdu(uint8 channel)
{
    LinNm_ChannelType *nm = &LinNm_Channels[channel];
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
        control |= LINNM_CTRL_REPEAT_MSG_REQ;
    }
    if (nm->networkRequested == TRUE) {
        control |= LINNM_CTRL_NM_DATA_BIT;
    }
    if ((nm->state == LINNM_STATE_READY_SLEEP) ||
        (nm->state == LINNM_STATE_READY_BUS_SLEEP) ||
        (nm->state == LINNM_STATE_PREPARE_BUS_SLEEP)) {
        control |= LINNM_CTRL_READY_SLEEP_BIT;
    }
    if (nm->wakeUpBit == TRUE) {
        control |= LINNM_CTRL_WAKEUP_BIT;
    }
    nm->pdu[0] = control;
    nm->pdu[1] = nm->nodeId;
    for (i = 0U; i < LINNM_USER_DATA_LENGTH; ++i) {
        nm->pdu[2U + i] = nm->userData[i];
    }
    nm->pdu[LINNM_PN_OFFSET] = (uint8)(txPnc >> 24U);
    nm->pdu[LINNM_PN_OFFSET + 1U] = (uint8)((txPnc >> 16U) & 0xFFU);
    nm->pdu[LINNM_PN_OFFSET + 2U] = (uint8)((txPnc >> 8U) & 0xFFU);
    nm->pdu[LINNM_PN_OFFSET + 3U] = (uint8)(txPnc & 0xFFU);
}

static void LinNm_SendPdu(uint8 channel)
{
    LinNm_ChannelType *nm = &LinNm_Channels[channel];
    PduInfoType info;

    if (nm->role == LINNM_ROLE_SLAVE) {
        return;
    }
    LinNm_BuildPdu(channel);
    info.SduDataPtr = nm->pdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)LINNM_NM_PDU_LENGTH;
    if ((LinIf_Transmit(LINNM_NM_PDU_ID, &info) == E_OK) ||
        (LinNm_Hal_Transmit(channel, nm->pdu, LINNM_NM_PDU_LENGTH) == E_OK)) {
        nm->txPending = TRUE;
        ++LinNm_Statistics.TxFrames;
    }
    nm->wakeUpBit = FALSE;
}

static void LinNm_EnterNormal(uint8 channel, boolean fromWakeup)
{
    LinNm_ChannelType *nm = &LinNm_Channels[channel];

    nm->state = LINNM_STATE_NORMAL;
    nm->repeatCounter = 3U;
    nm->repeatTimer = 0UL;
    nm->cycleTimer = 0UL;
    nm->timeoutTimer = 0UL;
    nm->sleepTimer = 0UL;
    nm->nmPduReceived = FALSE;
    if (fromWakeup == TRUE) {
        nm->wakeUpBit = TRUE;
        ++LinNm_Statistics.Wakeups;
    }
}

void LinNm_Init(void)
{
    uint8 ch;
    uint8 i;

    if (LinNm_ComMode != COMM_NO_COMMUNICATION) {
        ComM_Nm_BusSleepMode(LINNM_COMM_CHANNEL);
    }
    for (ch = 0U; ch < LINNM_NUM_CHANNELS; ++ch) {
        LinNm_Channels[ch].state = LINNM_STATE_BUS_SLEEP;
        LinNm_Channels[ch].role = LINNM_ROLE_MASTER;
        LinNm_Channels[ch].repeatTimer = 0UL;
        LinNm_Channels[ch].cycleTimer = 0UL;
        LinNm_Channels[ch].timeoutTimer = 0UL;
        LinNm_Channels[ch].sleepTimer = 0UL;
        LinNm_Channels[ch].networkRequested = FALSE;
        LinNm_Channels[ch].passiveWakeup = FALSE;
        LinNm_Channels[ch].nmPduReceived = FALSE;
        LinNm_Channels[ch].txPending = FALSE;
        LinNm_Channels[ch].wakeUpBit = FALSE;
        LinNm_Channels[ch].repeatCounter = 0U;
        LinNm_Channels[ch].nodeId = (uint8)(0x40U + ch);
        LinNm_Channels[ch].pncVector = 0UL;
        LinNm_Channels[ch].pncFilter = 0xFFFFFFFFUL;
        for (i = 0U; i < LINNM_USER_DATA_LENGTH; ++i) {
            LinNm_Channels[ch].userData[i] = 0U;
        }
        for (i = 0U; i < LINNM_NM_PDU_LENGTH; ++i) {
            LinNm_Channels[ch].pdu[i] = 0U;
        }
        LinNm_BuildPdu(ch);
    }
    LinNm_Statistics.TxFrames = 0UL;
    LinNm_Statistics.RxFrames = 0UL;
    LinNm_Statistics.Wakeups = 0UL;
    LinNm_Statistics.Sleeps = 0UL;
    LinNm_Statistics.MessageTimeouts = 0UL;
    LinNm_ComMode = COMM_NO_COMMUNICATION;
    LinNm_Initialized = TRUE;
}

void LinNm_MainFunction(void)
{
    uint8 ch;

    if (LinNm_Initialized == FALSE) {
        return;
    }
    for (ch = 0U; ch < LINNM_NUM_CHANNELS; ++ch) {
        LinNm_ChannelType *nm = &LinNm_Channels[ch];
        const uint32 repeatCycles = LinNm_MsToCycles(100UL);
        const uint32 cycleCycles = LinNm_MsToCycles(500UL);
        const uint32 timeoutCycles = LinNm_MsToCycles(2000UL);
        const uint32 readySleepCycles = LinNm_MsToCycles(1500UL);

        switch (nm->state) {
        case LINNM_STATE_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                nm->passiveWakeup = FALSE;
                LinNm_EnterNormal(ch, TRUE);
            }
            break;

        case LINNM_STATE_NORMAL:
            if (nm->networkRequested == TRUE) {
                nm->timeoutTimer = 0UL;
                nm->nmPduReceived = FALSE;
            } else if (nm->nmPduReceived == TRUE) {
                nm->nmPduReceived = FALSE;
                nm->timeoutTimer = 0UL;
            } else if (++nm->timeoutTimer >= timeoutCycles) {
                nm->state = LINNM_STATE_READY_SLEEP;
                nm->sleepTimer = 0UL;
                nm->nmPduReceived = FALSE;
                ++LinNm_Statistics.MessageTimeouts;
                break;
            } else {
                /* 保持 NORMAL。 */
            }
            if (nm->role == LINNM_ROLE_MASTER) {
                if (nm->repeatCounter > 0U) {
                    ++nm->repeatTimer;
                    if (nm->repeatTimer >= repeatCycles) {
                        nm->repeatTimer = 0UL;
                        LinNm_SendPdu(ch);
                        --nm->repeatCounter;
                    }
                } else {
                    ++nm->cycleTimer;
                    if (nm->cycleTimer >= cycleCycles) {
                        nm->cycleTimer = 0UL;
                        LinNm_SendPdu(ch);
                    }
                }
            } else {
                /* 从节点不主动发送 NM 帧。 */
            }
            break;

        case LINNM_STATE_READY_SLEEP:
            ++nm->sleepTimer;
            if ((nm->networkRequested == TRUE) ||
                (nm->nmPduReceived == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                boolean fromPassive = nm->passiveWakeup;

                nm->passiveWakeup = FALSE;
                nm->nmPduReceived = FALSE;
                LinNm_EnterNormal(ch, fromPassive);
            } else if (nm->sleepTimer >= readySleepCycles) {
                nm->state = LINNM_STATE_PREPARE_BUS_SLEEP;
                nm->sleepTimer = 0UL;
            } else {
                /* 保持 READY_SLEEP。 */
            }
            break;

        case LINNM_STATE_PREPARE_BUS_SLEEP:
            nm->state = LINNM_STATE_READY_BUS_SLEEP;
            nm->sleepTimer = 0UL;
            break;

        case LINNM_STATE_READY_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->nmPduReceived == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                boolean fromPassive = nm->passiveWakeup;

                nm->passiveWakeup = FALSE;
                nm->nmPduReceived = FALSE;
                LinNm_EnterNormal(ch, fromPassive);
            } else {
                ++nm->sleepTimer;
                if (nm->sleepTimer >= readySleepCycles) {
                    nm->state = LINNM_STATE_BUS_SLEEP;
                    nm->passiveWakeup = FALSE;
                    nm->wakeUpBit = FALSE;
                    nm->pncVector = 0UL;
                    nm->nmPduReceived = FALSE;
                    ++LinNm_Statistics.Sleeps;
                }
            }
            break;

        default:
            nm->state = LINNM_STATE_BUS_SLEEP;
            break;
        }
    }
    LinNm_SyncComMode();
}

Std_ReturnType LinNm_NetworkRequest(uint8 channel)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    LinNm_Channels[channel].networkRequested = TRUE;
    return E_OK;
}

Std_ReturnType LinNm_NetworkRelease(uint8 channel)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    LinNm_Channels[channel].networkRequested = FALSE;
    return E_OK;
}

Std_ReturnType LinNm_PassiveStartUp(uint8 channel)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (LinNm_Channels[channel].state != LINNM_STATE_NORMAL) {
        LinNm_Channels[channel].passiveWakeup = TRUE;
    }
    return E_OK;
}

uint8 LinNm_GetState(uint8 channel)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return LINNM_STATE_BUS_SLEEP;
    }
    return LinNm_Channels[channel].state;
}

Std_ReturnType LinNm_SetRole(uint8 channel, LinNm_RoleType role)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS) ||
        (role > LINNM_ROLE_SLAVE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    LinNm_Channels[channel].role = role;
    return E_OK;
}

LinNm_RoleType LinNm_GetRole(uint8 channel)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return LINNM_ROLE_MASTER;
    }
    return LinNm_Channels[channel].role;
}

Std_ReturnType LinNm_SetNodeId(uint8 channel, uint8 NodeId)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    LinNm_Channels[channel].nodeId = NodeId;
    return E_OK;
}

uint8 LinNm_GetNodeId(uint8 channel)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return 0U;
    }
    return LinNm_Channels[channel].nodeId;
}

Std_ReturnType LinNm_GetPduData(uint8 channel, uint8 *data, uint8 *length)
{
    uint8 i;

    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS) ||
        (data == NULL_PTR) || (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    LinNm_BuildPdu(channel);
    for (i = 0U; i < LINNM_NM_PDU_LENGTH; ++i) {
        data[i] = LinNm_Channels[channel].pdu[i];
    }
    *length = LINNM_NM_PDU_LENGTH;
    return E_OK;
}

void LinNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % LINNM_NUM_CHANNELS);
    LinNm_ChannelType *nm;
    uint8 i;
    uint32 pnc = 0UL;

    if ((LinNm_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < LINNM_NM_PDU_LENGTH)) {
        return;
    }
    nm = &LinNm_Channels[channel];
    for (i = 0U; i < LINNM_NM_PDU_LENGTH; ++i) {
        nm->pdu[i] = PduInfoPtr->SduDataPtr[i];
    }
    pnc = ((uint32)nm->pdu[LINNM_PN_OFFSET] << 24U) |
          ((uint32)nm->pdu[LINNM_PN_OFFSET + 1U] << 16U) |
          ((uint32)nm->pdu[LINNM_PN_OFFSET + 2U] << 8U) |
          (uint32)nm->pdu[LINNM_PN_OFFSET + 3U];
    nm->pncVector = pnc & nm->pncFilter;
    if (Pnc_IsInitialized() == TRUE) {
        (void)Pnc_ParseRxPnValue(channel, nm->pncVector);
    }
    nm->timeoutTimer = 0UL;
    nm->nmPduReceived = TRUE;
    ++LinNm_Statistics.RxFrames;

    if (nm->state == LINNM_STATE_BUS_SLEEP) {
        LinNm_EnterNormal(channel, TRUE);
    }
    if ((nm->pdu[0] & LINNM_CTRL_READY_SLEEP_BIT) != 0U) {
        if (nm->role == LINNM_ROLE_SLAVE) {
            /* 从节点服从主节点休眠指令，清除本周期接收标志避免立即回唤醒。 */
            nm->state = LINNM_STATE_READY_SLEEP;
            nm->sleepTimer = 0UL;
            nm->nmPduReceived = FALSE;
            nm->networkRequested = FALSE;
        } else if ((nm->state == LINNM_STATE_READY_SLEEP) ||
                   (nm->state == LINNM_STATE_READY_BUS_SLEEP)) {
            nm->nmPduReceived = FALSE;
            LinNm_EnterNormal(channel, FALSE);
            ComM_Nm_NetworkMode(LINNM_COMM_CHANNEL);
        } else {
            /* 主节点保持当前状态。 */
        }
    }
    LinNm_SyncComMode();
}

void LinNm_TxConfirmation(PduIdType TxPduId)
{
    uint8 ch;

    if ((LinNm_Initialized == FALSE) || (TxPduId != LINNM_NM_PDU_ID)) {
        return;
    }
    for (ch = 0U; ch < LINNM_NUM_CHANNELS; ++ch) {
        LinNm_Channels[ch].txPending = FALSE;
    }
}

uint32 LinNm_GetPncVector(uint8 channel)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return 0UL;
    }
    return LinNm_Channels[channel].pncVector;
}

Std_ReturnType LinNm_SetPncFilterMask(uint8 channel, uint32 mask)
{
    if ((LinNm_Initialized == FALSE) || (channel >= LINNM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    LinNm_Channels[channel].pncFilter = mask;
    return E_OK;
}

Std_ReturnType LinNm_GetStatistics(LinNm_StatisticsType *stats)
{
    if ((LinNm_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_GET_MODE,
                       (LinNm_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                    : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = LinNm_Statistics;
    return E_OK;
}

void LinNm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINNM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_LINNM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
