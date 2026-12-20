/**
 * @file    J1939Nm.c
 * @brief   J1939Nm 实现：NAME 仲裁地址声明 + 命令处理 + 节点监控 + NM 状态机。
 */

#include "J1939Nm.h"
#include "CanIf.h"
#include "ComM.h"
#include "Bsw_Vin.h"
#include "Det.h"

#define J1939NM_FRAME_LENGTH            ((uint8)8U)
#define J1939NM_CLAIM_TIME              ((uint16)10U)
#define J1939NM_CANNOT_CLAIM_TIME       ((uint16)50U)
#define J1939NM_REPEAT_MESSAGE_TIME     ((uint16)50U)
#define J1939NM_TIMEOUT_TIME            ((uint16)200U)
#define J1939NM_WAIT_BUS_SLEEP_TIME     ((uint16)150U)
#define J1939NM_MAX_NODES               ((uint8)8U)
#define J1939NM_NAME_MASK48             ((uint64)0x0000FFFFFFFFFFFFULL)

typedef struct J1939Nm_NodeType_tag {
    uint8   address;
    boolean used;
    boolean online;
    uint16  timer;
} J1939Nm_NodeType;

typedef struct J1939Nm_ChannelType_tag {
    J1939Nm_StateType              state;
    J1939Nm_AddressClaimStateType  claimState;
    uint16                         repeatTimer;
    uint16                         timeoutTimer;
    uint16                         sleepTimer;
    uint16                         claimTimer;
    boolean                        networkRequested;
    boolean                        passiveWakeup;
    boolean                        nmPduReceived;
    boolean                        txPending;
    uint64                         name;
    uint8                          preferredAddress;
    uint8                          address;
    uint8                          pdu[J1939NM_FRAME_LENGTH];
    J1939Nm_NodeType               nodes[J1939NM_MAX_NODES];
} J1939Nm_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static J1939Nm_ChannelType J1939Nm_Channels[J1939NM_NUM_CHANNELS];
static J1939Nm_StatisticsType J1939Nm_Statistics;
static boolean J1939Nm_ComActive[J1939NM_NUM_CHANNELS];
static uint8 J1939Nm_WireMode;
static boolean J1939Nm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define J1939NM_WEAK    __attribute__((weak))
#else
#define J1939NM_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

J1939NM_WEAK Std_ReturnType J1939Nm_Hal_Transmit(uint8 channel,
                                                 const uint8 *data,
                                                 uint16 length)
{
    (void)channel;
    (void)data;
    (void)length;
    return E_OK;
}

J1939NM_WEAK Std_ReturnType J1939Nm_Hal_TransmitFrame(uint8 channel,
                                                      uint32 canId,
                                                      const uint8 *data,
                                                      uint8 length)
{
    (void)channel;
    (void)canId;
    (void)data;
    (void)length;
    return E_OK;
}

static uint32 J1939Nm_Cycles(uint16 legacyCycles)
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

static void J1939Nm_ComNetworkMode(uint8 channel)
{
    if (channel < 2U) {
        ComM_Nm_NetworkMode(channel);
        J1939Nm_ComActive[channel] = TRUE;
    }
}

static void J1939Nm_ComPrepareBusSleep(uint8 channel)
{
    if (channel < 2U) {
        ComM_Nm_PrepareBusSleepMode(channel);
        J1939Nm_ComActive[channel] = TRUE;
    }
}

static void J1939Nm_ComBusSleep(uint8 channel)
{
    if (channel < 2U) {
        ComM_Nm_BusSleepMode(channel);
        J1939Nm_ComActive[channel] = FALSE;
    }
}

static uint64 J1939Nm_ReadName48(const uint8 *data)
{
    uint64 name = 0UL;
    uint8 i;

    for (i = 0U; i < 6U; ++i) {
        name = (name << 8U) | (uint64)data[i];
    }
    return name;
}

static void J1939Nm_WriteName48(uint8 *data, uint64 name)
{
    uint8 i;

    for (i = 0U; i < 6U; ++i) {
        data[5U - i] = (uint8)(name & 0xFFU);
        name >>= 8U;
    }
}

static void J1939Nm_WriteName64Le(uint8 *data, uint64 name)
{
    uint8 i;

    for (i = 0U; i < 8U; ++i) {
        data[i] = (uint8)(name & 0xFFU);
        name >>= 8U;
    }
}

static uint64 J1939Nm_ReadName64Le(const uint8 *data)
{
    uint64 name = 0UL;
    uint8 i;

    for (i = 0U; i < 8U; ++i) {
        name |= ((uint64)data[i]) << (8U * i);
    }
    return name;
}

Std_ReturnType J1939Nm_BuildCanId(uint8 Priority, uint32 Pgn, uint8 SrcAddr,
                                  uint8 DstAddr, uint32 *CanId)
{
    uint32 pgn;
    uint8 pf;
    uint8 ps;

    if (CanId == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    pgn = Pgn & 0x3FFFFUL;
    pf = (uint8)((pgn >> 8U) & 0xFFUL);
    ps = (pf < 0xF0U) ? DstAddr : (uint8)(pgn & 0xFFUL);
    *CanId = (((uint32)(Priority & 0x07U)) << 26U) |
             (((pgn >> 17U) & 0x01UL) << 25U) |
             (((pgn >> 16U) & 0x01UL) << 24U) |
             ((uint32)pf << 16U) |
             ((uint32)ps << 8U) |
             (uint32)SrcAddr;
    return E_OK;
}

Std_ReturnType J1939Nm_ParseCanId(uint32 CanId, uint32 *Pgn, uint8 *Priority,
                                  uint8 *SrcAddr, uint8 *DstAddr)
{
    uint8 pf;
    uint8 ps;

    if ((Pgn == NULL_PTR) || (Priority == NULL_PTR) ||
        (SrcAddr == NULL_PTR) || (DstAddr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    pf = (uint8)((CanId >> 16U) & 0xFFU);
    ps = (uint8)((CanId >> 8U) & 0xFFU);
    *Priority = (uint8)((CanId >> 26U) & 0x07U);
    *SrcAddr = (uint8)(CanId & 0xFFU);
    *DstAddr = (pf < 0xF0U) ? ps : 0xFFU;
    *Pgn = (((CanId >> 25U) & 0x01UL) << 17U) |
           (((CanId >> 24U) & 0x01UL) << 16U) |
           ((uint32)pf << 8U) |
           ((pf < 0xF0U) ? 0UL : (uint32)ps);
    return E_OK;
}

static Std_ReturnType J1939Nm_SendStandard(uint8 channel, uint8 type,
                                           uint8 address)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];
    uint8 frame[J1939NM_FRAME_LENGTH];
    uint8 i;
    uint32 pgn;
    uint32 canId;
    uint8 dst;
    uint8 src;
    Std_ReturnType ret;

    for (i = 0U; i < J1939NM_FRAME_LENGTH; ++i) {
        frame[i] = 0xFFU;
    }
    src = (type == J1939NM_MSG_CANNOT_CLAIM) ? 0xFEU : nm->address;
    dst = 0xFFU;
    if (type == J1939NM_MSG_ADDRESS_CLAIM) {
        pgn = J1939NM_PGN_ADDRESS_CLAIMED;
        J1939Nm_WriteName64Le(frame, nm->name);
    } else if (type == J1939NM_MSG_REQUEST_ADDRESS) {
        pgn = J1939NM_PGN_REQUEST_ADDRESS;
        frame[0] = 0x00U;
        frame[1] = 0xEEU;
        frame[2] = 0x00U;
        frame[3] = 0xFFU;
    } else if (type == J1939NM_MSG_COMMAND_SLEEP) {
        pgn = J1939NM_PGN_COMMAND_SLEEP;
        frame[0] = address;
        frame[1] = 0xFFU;
    } else if (type == J1939NM_MSG_NM) {
        pgn = J1939NM_PGN_NM;
        frame[0] = nm->address;
        frame[1] = (nm->networkRequested != FALSE) ? 0x01U : 0x00U;
    } else {
        pgn = J1939NM_PGN_ADDRESS_CLAIMED;
        frame[0] = address;
    }
    if (J1939Nm_BuildCanId(6U, pgn, src, dst, &canId) != E_OK) {
        return E_NOT_OK;
    }
    ret = J1939Nm_Hal_TransmitFrame(channel, canId, frame,
                                    J1939NM_FRAME_LENGTH);
    if (ret == E_OK) {
        ++J1939Nm_Statistics.TxFrames;
        if (type == J1939NM_MSG_ADDRESS_CLAIM) {
            ++J1939Nm_Statistics.AddressClaims;
        }
        for (i = 0U; i < J1939NM_FRAME_LENGTH; ++i) {
            nm->pdu[i] = frame[i];
        }
    }
    nm->txPending = (ret == E_OK) ? TRUE : FALSE;
    return ret;
}

static Std_ReturnType J1939Nm_SendFrame(uint8 channel, PduIdType pduId,
                                         uint8 type, uint8 address)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];
    PduInfoType info;
    uint8 i;
    Std_ReturnType ret;

    if (J1939Nm_WireMode == J1939NM_WIRE_STANDARD) {
        return J1939Nm_SendStandard(channel, type, address);
    }
    nm->pdu[0] = type;
    nm->pdu[1] = address;
    for (i = 2U; i < J1939NM_FRAME_LENGTH; ++i) {
        nm->pdu[i] = 0U;
    }
    if (type == J1939NM_MSG_ADDRESS_CLAIM) {
        J1939Nm_WriteName48(&nm->pdu[2], nm->name & J1939NM_NAME_MASK48);
    }
    info.SduDataPtr = nm->pdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)J1939NM_FRAME_LENGTH;
    ret = E_NOT_OK;
    if ((CanIf_IsInitialized() == TRUE) && (pduId < 8U)) {
        ret = CanIf_Transmit(pduId, &info);
    }
    if (ret != E_OK) {
        ret = J1939Nm_Hal_Transmit(channel, nm->pdu, J1939NM_FRAME_LENGTH);
    }
    if (ret == E_OK) {
        ++J1939Nm_Statistics.TxFrames;
        if (type == J1939NM_MSG_ADDRESS_CLAIM) {
            ++J1939Nm_Statistics.AddressClaims;
        }
    }
    nm->txPending = (ret == E_OK) ? TRUE : FALSE;
    return ret;
}

static void J1939Nm_UpdateNode(uint8 channel, uint8 address)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];
    uint8 i;
    uint8 slot = J1939NM_MAX_NODES;

    for (i = 0U; i < J1939NM_MAX_NODES; ++i) {
        if ((nm->nodes[i].used == TRUE) && (nm->nodes[i].address == address)) {
            slot = i;
            break;
        }
        if ((nm->nodes[i].used == FALSE) && (slot == J1939NM_MAX_NODES)) {
            slot = i;
        }
    }
    if (slot < J1939NM_MAX_NODES) {
        nm->nodes[slot].used = TRUE;
        nm->nodes[slot].address = address;
        nm->nodes[slot].online = TRUE;
        nm->nodes[slot].timer = (uint16)J1939Nm_Cycles(J1939NM_TIMEOUT_TIME);
    }
}

static void J1939Nm_AgeNodes(uint8 channel)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];
    uint8 i;

    for (i = 0U; i < J1939NM_MAX_NODES; ++i) {
        if ((nm->nodes[i].used == TRUE) && (nm->nodes[i].online == TRUE)) {
            if (nm->nodes[i].timer > 0U) {
                --nm->nodes[i].timer;
            }
            if (nm->nodes[i].timer == 0U) {
                nm->nodes[i].used = FALSE;
                nm->nodes[i].online = FALSE;
                ++J1939Nm_Statistics.NodeTimeouts;
            }
        }
    }
}

static void J1939Nm_AddressClaimMain(uint8 channel)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];
    PduIdType pduId = (PduIdType)(J1939NM_AC_PDU_BASE +
                                  (PduIdType)channel);

    switch (nm->claimState) {
    case J1939NM_AC_NOT_CLAIMED:
        if (nm->address > J1939NM_MAX_ADDRESS) {
            nm->claimState = J1939NM_AC_CANNOT_CLAIM;
            nm->claimTimer = 0U;
        } else if (J1939Nm_SendFrame(channel, pduId,
                                     J1939NM_MSG_ADDRESS_CLAIM,
                                     nm->address) == E_OK) {
            nm->claimState = J1939NM_AC_CLAIMING;
            nm->claimTimer = 0U;
        } else {
            /* 发送失败下周期重试。 */
        }
        break;

    case J1939NM_AC_CLAIMING:
        if (++nm->claimTimer >=
            (uint16)J1939Nm_Cycles(J1939NM_CLAIM_TIME)) {
            nm->claimState = J1939NM_AC_CLAIMED;
        }
        break;

    case J1939NM_AC_CANNOT_CLAIM:
        if (++nm->claimTimer >=
            (uint16)J1939Nm_Cycles(J1939NM_CANNOT_CLAIM_TIME)) {
            nm->claimState = J1939NM_AC_NOT_CLAIMED;
            nm->claimTimer = 0U;
        }
        break;

    case J1939NM_AC_CLAIMED:
    default:
        break;
    }
}

static void J1939Nm_EnterNormal(uint8 channel)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];

    nm->state = J1939NM_STATE_NORMAL;
    nm->repeatTimer = 0U;
    nm->timeoutTimer = 0U;
    nm->sleepTimer = 0U;
    nm->nmPduReceived = FALSE;
    ++J1939Nm_Statistics.Wakeups;
    J1939Nm_ComNetworkMode(channel);
}

void J1939Nm_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < J1939NM_NUM_CHANNELS; ++ch) {
        if (J1939Nm_ComActive[ch] == TRUE) {
            ComM_Nm_BusSleepMode(ch);
            J1939Nm_ComActive[ch] = FALSE;
        }
        J1939Nm_Channels[ch].state = J1939NM_STATE_BUS_SLEEP;
        J1939Nm_Channels[ch].claimState = J1939NM_AC_NOT_CLAIMED;
        J1939Nm_Channels[ch].repeatTimer = 0U;
        J1939Nm_Channels[ch].timeoutTimer = 0U;
        J1939Nm_Channels[ch].sleepTimer = 0U;
        J1939Nm_Channels[ch].claimTimer = 0U;
        J1939Nm_Channels[ch].networkRequested = FALSE;
        J1939Nm_Channels[ch].passiveWakeup = FALSE;
        J1939Nm_Channels[ch].nmPduReceived = FALSE;
        J1939Nm_Channels[ch].txPending = FALSE;
        J1939Nm_Channels[ch].name = 0x0000000000000100ULL + (uint64)ch;
        J1939Nm_Channels[ch].preferredAddress =
            (uint8)(J1939NM_DEFAULT_ADDRESS + ch);
        J1939Nm_Channels[ch].address =
            (uint8)(J1939NM_DEFAULT_ADDRESS + ch);
        for (i = 0U; i < J1939NM_FRAME_LENGTH; ++i) {
            J1939Nm_Channels[ch].pdu[i] = 0U;
        }
        for (i = 0U; i < J1939NM_MAX_NODES; ++i) {
            J1939Nm_Channels[ch].nodes[i].used = FALSE;
            J1939Nm_Channels[ch].nodes[i].online = FALSE;
            J1939Nm_Channels[ch].nodes[i].address = 0U;
            J1939Nm_Channels[ch].nodes[i].timer = 0U;
        }
    }
    J1939Nm_Statistics.TxFrames = 0UL;
    J1939Nm_Statistics.RxFrames = 0UL;
    J1939Nm_Statistics.AddressClaims = 0UL;
    J1939Nm_Statistics.Conflicts = 0UL;
    J1939Nm_Statistics.Wakeups = 0UL;
    J1939Nm_Statistics.Sleeps = 0UL;
    J1939Nm_Statistics.NodeTimeouts = 0UL;
    J1939Nm_WireMode = J1939NM_WIRE_COMPACT;
    J1939Nm_Initialized = TRUE;
}

void J1939Nm_MainFunction(void)
{
    uint8 ch;

    if (J1939Nm_Initialized == FALSE) {
        return;
    }
    for (ch = 0U; ch < J1939NM_NUM_CHANNELS; ++ch) {
        J1939Nm_ChannelType *nm = &J1939Nm_Channels[ch];

        J1939Nm_AgeNodes(ch);
        J1939Nm_AddressClaimMain(ch);

        switch (nm->state) {
        case J1939NM_STATE_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                nm->passiveWakeup = FALSE;
                J1939Nm_EnterNormal(ch);
            }
            break;

        case J1939NM_STATE_NORMAL:
            if (nm->networkRequested == TRUE) {
                nm->timeoutTimer = 0U;
                nm->nmPduReceived = FALSE;
            } else if (nm->nmPduReceived == TRUE) {
                nm->nmPduReceived = FALSE;
                nm->timeoutTimer = 0U;
            } else if (++nm->timeoutTimer >=
                       (uint16)J1939Nm_Cycles(J1939NM_TIMEOUT_TIME)) {
                nm->state = J1939NM_STATE_READY_SLEEP;
                nm->sleepTimer = 0U;
                nm->nmPduReceived = FALSE;
                break;
            } else {
                /* 保持 NORMAL。 */
            }
            if (++nm->repeatTimer >=
                   (uint16)J1939Nm_Cycles(J1939NM_REPEAT_MESSAGE_TIME)) {
                nm->repeatTimer = 0U;
                (void)J1939Nm_SendFrame(ch,
                                        (PduIdType)(J1939NM_NM_PDU_BASE +
                                                    (PduIdType)ch),
                                        J1939NM_MSG_NM, nm->address);
            }
            break;

        case J1939NM_STATE_READY_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->nmPduReceived == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                nm->passiveWakeup = FALSE;
                nm->nmPduReceived = FALSE;
                J1939Nm_EnterNormal(ch);
            } else if (++nm->sleepTimer >=
                       (uint16)J1939Nm_Cycles(J1939NM_WAIT_BUS_SLEEP_TIME)) {
                nm->state = J1939NM_STATE_PREPARE_BUS_SLEEP;
                nm->sleepTimer = 0U;
            } else {
                /* 保持 READY_SLEEP。 */
            }
            break;

        case J1939NM_STATE_PREPARE_BUS_SLEEP:
            J1939Nm_ComPrepareBusSleep(ch);
            nm->state = J1939NM_STATE_READY_BUS_SLEEP;
            nm->sleepTimer = 0U;
            break;

        case J1939NM_STATE_READY_BUS_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->nmPduReceived == TRUE) ||
                (nm->passiveWakeup == TRUE)) {
                nm->passiveWakeup = FALSE;
                nm->nmPduReceived = FALSE;
                J1939Nm_EnterNormal(ch);
            } else if (++nm->sleepTimer >=
                       (uint16)J1939Nm_Cycles(J1939NM_WAIT_BUS_SLEEP_TIME)) {
                uint8 i;

                nm->state = J1939NM_STATE_BUS_SLEEP;
                nm->nmPduReceived = FALSE;
                for (i = 0U; i < J1939NM_MAX_NODES; ++i) {
                    nm->nodes[i].used = FALSE;
                    nm->nodes[i].online = FALSE;
                    nm->nodes[i].address = 0U;
                    nm->nodes[i].timer = 0U;
                }
                ++J1939Nm_Statistics.Sleeps;
                J1939Nm_ComBusSleep(ch);
            } else {
                /* 保持 READY_BUS_SLEEP。 */
            }
            break;

        default:
            nm->state = J1939NM_STATE_BUS_SLEEP;
            break;
        }
    }
}

Std_ReturnType J1939Nm_NetworkRequest(uint8 channel)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    J1939Nm_Channels[channel].networkRequested = TRUE;
    return E_OK;
}

Std_ReturnType J1939Nm_NetworkRelease(uint8 channel)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    J1939Nm_Channels[channel].networkRequested = FALSE;
    return E_OK;
}

Std_ReturnType J1939Nm_PassiveStartUp(uint8 channel)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (J1939Nm_Channels[channel].state != J1939NM_STATE_NORMAL) {
        J1939Nm_Channels[channel].passiveWakeup = TRUE;
    }
    return E_OK;
}

uint8 J1939Nm_GetState(uint8 channel)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return J1939NM_STATE_BUS_SLEEP;
    }
    return J1939Nm_Channels[channel].state;
}

Std_ReturnType J1939Nm_SetName(uint8 channel, uint64 name)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    J1939Nm_Channels[channel].name = name;
    return E_OK;
}

uint64 J1939Nm_GetName(uint8 channel)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return 0UL;
    }
    return J1939Nm_Channels[channel].name;
}

Std_ReturnType J1939Nm_SetPreferredAddress(uint8 channel, uint8 address)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS) ||
        (address > J1939NM_MAX_ADDRESS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    J1939Nm_Channels[channel].preferredAddress = address;
    J1939Nm_Channels[channel].address = address;
    return E_OK;
}

uint8 J1939Nm_GetAddress(uint8 channel)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return J1939NM_NULL_ADDRESS;
    }
    return J1939Nm_Channels[channel].address;
}

Std_ReturnType J1939Nm_StartAddressClaim(uint8 channel)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    J1939Nm_Channels[channel].claimState = J1939NM_AC_NOT_CLAIMED;
    J1939Nm_Channels[channel].claimTimer = 0U;
    return E_OK;
}

static void J1939Nm_HandleAddressClaim(uint8 channel, uint8 remoteAddress,
                                       uint64 remoteName)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];
    uint64 localName = nm->name;

    J1939Nm_UpdateNode(channel, remoteAddress);
    if ((remoteAddress == nm->address) && (remoteName < localName)) {
        /* 对端 NAME 优先级更高（数值更小），本节点让出地址。 */
        ++J1939Nm_Statistics.Conflicts;
        (void)J1939Nm_SendFrame(channel,
                                (PduIdType)(J1939NM_AC_PDU_BASE +
                                            (PduIdType)channel),
                                J1939NM_MSG_CANNOT_CLAIM,
                                J1939NM_NULL_ADDRESS);
        nm->claimState = J1939NM_AC_CANNOT_CLAIM;
        nm->claimTimer = 0U;
        if (nm->address < J1939NM_MAX_ADDRESS) {
            ++nm->address;
        } else {
            nm->address = J1939NM_NULL_ADDRESS;
        }
    } else if ((remoteAddress == nm->address) && (remoteName > localName)) {
        /* 本节点 NAME 优先级更高，保持地址并可重新声明。 */
        if (nm->claimState == J1939NM_AC_CLAIMED) {
            (void)J1939Nm_SendFrame(channel,
                                    (PduIdType)(J1939NM_AC_PDU_BASE +
                                                (PduIdType)channel),
                                    J1939NM_MSG_ADDRESS_CLAIM,
                                    nm->address);
        }
    } else {
        /* 地址不同或相同 NAME（回环）忽略。 */
    }
}

static void J1939Nm_HandleRequestAddress(uint8 channel, uint8 requestAddress)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];

    if ((requestAddress == J1939NM_NULL_ADDRESS) ||
        (requestAddress == nm->address)) {
        if ((nm->claimState == J1939NM_AC_CANNOT_CLAIM) ||
            (nm->address > J1939NM_MAX_ADDRESS)) {
            (void)J1939Nm_SendFrame(channel,
                                    (PduIdType)(J1939NM_AC_PDU_BASE +
                                                (PduIdType)channel),
                                    J1939NM_MSG_CANNOT_CLAIM,
                                    J1939NM_NULL_ADDRESS);
        } else {
            (void)J1939Nm_SendFrame(channel,
                                    (PduIdType)(J1939NM_AC_PDU_BASE +
                                                (PduIdType)channel),
                                    J1939NM_MSG_ADDRESS_CLAIM,
                                    nm->address);
        }
    }
}

static void J1939Nm_HandleCommandSleep(uint8 channel, uint8 targetAddress)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];

    if (((targetAddress == J1939NM_NULL_ADDRESS) ||
         (targetAddress == nm->address)) &&
        (nm->state != J1939NM_STATE_BUS_SLEEP)) {
        nm->networkRequested = FALSE;
        nm->nmPduReceived = FALSE;
        nm->state = J1939NM_STATE_READY_SLEEP;
        nm->sleepTimer = 0U;
    }
}

static void J1939Nm_HandleNmFrame(uint8 channel, uint8 senderAddress)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];

    nm->timeoutTimer = 0U;
    nm->repeatTimer = 0U;
    nm->nmPduReceived = TRUE;
    J1939Nm_UpdateNode(channel, senderAddress);
    if ((nm->state == J1939NM_STATE_BUS_SLEEP) ||
        (nm->state == J1939NM_STATE_READY_SLEEP) ||
        (nm->state == J1939NM_STATE_READY_BUS_SLEEP)) {
        J1939Nm_EnterNormal(channel);
    }
}

void J1939Nm_RxStandardFrame(uint8 Channel, uint32 CanId, const uint8 *Data,
                             uint8 Length)
{
    uint32 pgn = 0UL;
    uint8 priority = 0U;
    uint8 src = 0U;
    uint8 dst = 0U;

    if ((J1939Nm_Initialized == FALSE) || (Data == NULL_PTR) ||
        (Length < 8U) || (Channel >= J1939NM_NUM_CHANNELS)) {
        return;
    }
    if (J1939Nm_ParseCanId(CanId, &pgn, &priority, &src, &dst) != E_OK) {
        return;
    }
    (void)priority;
    ++J1939Nm_Statistics.RxFrames;
    if (pgn == J1939NM_PGN_ADDRESS_CLAIMED) {
        J1939Nm_HandleAddressClaim(Channel, src,
                                   J1939Nm_ReadName64Le(Data));
    } else if (pgn == J1939NM_PGN_REQUEST_ADDRESS) {
        if ((((uint32)Data[0]) | ((uint32)Data[1] << 8U) |
             ((uint32)Data[2] << 16U)) == J1939NM_PGN_ADDRESS_CLAIMED) {
            J1939Nm_HandleRequestAddress(Channel, dst);
        }
    } else if (pgn == J1939NM_PGN_COMMAND_SLEEP) {
        J1939Nm_HandleCommandSleep(Channel, Data[0]);
    } else if (pgn == J1939NM_PGN_NM) {
        J1939Nm_HandleNmFrame(Channel, src);
    } else {
        /* 忽略其它 PGN。 */
    }
}

void J1939Nm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % J1939NM_NUM_CHANNELS);
    J1939Nm_ChannelType *nm;
    uint8 i;

    if ((J1939Nm_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < J1939NM_FRAME_LENGTH)) {
        return;
    }
    nm = &J1939Nm_Channels[channel];
    for (i = 0U; i < J1939NM_FRAME_LENGTH; ++i) {
        nm->pdu[i] = PduInfoPtr->SduDataPtr[i];
    }
    ++J1939Nm_Statistics.RxFrames;

    switch (nm->pdu[0]) {
    case J1939NM_MSG_NM:
        J1939Nm_HandleNmFrame(channel, nm->pdu[1]);
        break;

    case J1939NM_MSG_ADDRESS_CLAIM:
        J1939Nm_HandleAddressClaim(channel, nm->pdu[1],
                                   J1939Nm_ReadName48(&nm->pdu[2]));
        break;

    case J1939NM_MSG_CANNOT_CLAIM:
        if ((nm->pdu[1] == nm->address) &&
            (nm->claimState != J1939NM_AC_CANNOT_CLAIM)) {
            nm->claimState = J1939NM_AC_CANNOT_CLAIM;
            nm->claimTimer = 0U;
            if (nm->address < J1939NM_MAX_ADDRESS) {
                ++nm->address;
            } else {
                nm->address = J1939NM_NULL_ADDRESS;
            }
        }
        break;

    case J1939NM_MSG_REQUEST_ADDRESS:
        J1939Nm_HandleRequestAddress(channel, nm->pdu[1]);
        break;

    case J1939NM_MSG_COMMAND_SLEEP:
        J1939Nm_HandleCommandSleep(channel, nm->pdu[1]);
        break;

    default:
        break;
    }
}

void J1939Nm_TxConfirmation(PduIdType TxPduId)
{
    uint8 channel = (uint8)(TxPduId % J1939NM_NUM_CHANNELS);

    if (J1939Nm_Initialized == FALSE) {
        return;
    }
    J1939Nm_Channels[channel].txPending = FALSE;
}

uint8 J1939Nm_GetAddressClaimState(uint8 channel)
{
    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return J1939NM_AC_NOT_CLAIMED;
    }
    return J1939Nm_Channels[channel].claimState;
}

boolean J1939Nm_IsNodeOnline(uint8 channel, uint8 address)
{
    uint8 i;

    if ((J1939Nm_Initialized == FALSE) ||
        (channel >= J1939NM_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return FALSE;
    }
    for (i = 0U; i < J1939NM_MAX_NODES; ++i) {
        if ((J1939Nm_Channels[channel].nodes[i].used == TRUE) &&
            (J1939Nm_Channels[channel].nodes[i].address == address) &&
            (J1939Nm_Channels[channel].nodes[i].online == TRUE)) {
            return TRUE;
        }
    }
    return FALSE;
}

Std_ReturnType J1939Nm_GetStatistics(J1939Nm_StatisticsType *stats)
{
    if ((J1939Nm_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_GET_MODE,
                       (J1939Nm_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                      : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = J1939Nm_Statistics;
    return E_OK;
}

Std_ReturnType J1939Nm_SetWireMode(uint8 Mode)
{
    if (J1939Nm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((Mode != J1939NM_WIRE_COMPACT) && (Mode != J1939NM_WIRE_STANDARD)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    J1939Nm_WireMode = Mode;
    return E_OK;
}

Std_ReturnType J1939Nm_GetWireMode(uint8 *Mode)
{
    if (Mode == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *Mode = J1939Nm_WireMode;
    return E_OK;
}

void J1939Nm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939NM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_J1939NM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
