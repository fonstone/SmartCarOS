/**
 * @file    J1939Nm.c
 * @brief   J1939Nm 实现：地址声明 + NM 状态机 + 报文收发。
 */

#include "J1939Nm.h"
#include "CanIf.h"
#include "ComM.h"
#include "Det.h"

#define J1939NM_FRAME_LENGTH            ((uint8)8U)
#define J1939NM_CLAIM_TIME              ((uint16)10U)    /* 100ms */
#define J1939NM_CANNOT_CLAIM_TIME       ((uint16)50U)    /* 500ms */
#define J1939NM_REPEAT_MESSAGE_TIME     ((uint16)50U)    /* 500ms */
#define J1939NM_TIMEOUT_TIME            ((uint16)200U)   /* 2000ms */
#define J1939NM_WAIT_BUS_SLEEP_TIME     ((uint16)150U)   /* 1500ms */

typedef struct J1939Nm_ChannelType_tag {
    J1939Nm_StateType              state;
    J1939Nm_AddressClaimStateType  claimState;
    uint16                         repeatTimer;
    uint16                         timeoutTimer;
    uint16                         sleepTimer;
    uint16                         claimTimer;
    boolean                        networkRequested;
    boolean                        txPending;
    uint8                          address;
    uint8                          pdu[J1939NM_FRAME_LENGTH];
} J1939Nm_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static J1939Nm_ChannelType J1939Nm_Channels[J1939NM_NUM_CHANNELS];
static boolean J1939Nm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  发送 8 字节 J1939 NM 报文。
 */
static Std_ReturnType J1939Nm_SendFrame(uint8 channel, PduIdType pduId,
                                        uint8 type, uint8 address)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];
    PduInfoType info;
    uint8 i;

    nm->pdu[0] = type;
    nm->pdu[1] = address;
    for (i = 2U; i < J1939NM_FRAME_LENGTH; ++i) {
        nm->pdu[i] = 0U;
    }

    info.SduDataPtr = nm->pdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)J1939NM_FRAME_LENGTH;

    return CanIf_Transmit(pduId, &info);
}

/**
 * @brief  推进地址声明状态机。
 */
static void J1939Nm_AddressClaimMain(uint8 channel)
{
    J1939Nm_ChannelType *nm = &J1939Nm_Channels[channel];
    PduIdType pduId = (PduIdType)(J1939NM_AC_PDU_BASE + (PduIdType)channel);

    switch (nm->claimState) {
    case J1939NM_AC_NOT_CLAIMED:
        if (J1939Nm_SendFrame(channel, pduId, J1939NM_MSG_ADDRESS_CLAIM,
                              nm->address) == E_OK) {
            nm->claimState = J1939NM_AC_CLAIMING;
            nm->claimTimer = 0U;
        }
        break;

    case J1939NM_AC_CLAIMING:
        if (++nm->claimTimer >= J1939NM_CLAIM_TIME) {
            nm->claimState = J1939NM_AC_CLAIMED;
        }
        break;

    case J1939NM_AC_CANNOT_CLAIM:
        if (++nm->claimTimer >= J1939NM_CANNOT_CLAIM_TIME) {
            nm->claimState = J1939NM_AC_NOT_CLAIMED;
            nm->claimTimer = 0U;
        }
        break;

    case J1939NM_AC_CLAIMED:
    default:
        break;
    }
}

void J1939Nm_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < J1939NM_NUM_CHANNELS; ++ch) {
        J1939Nm_Channels[ch].state = J1939NM_STATE_BUS_SLEEP;
        J1939Nm_Channels[ch].claimState = J1939NM_AC_NOT_CLAIMED;
        J1939Nm_Channels[ch].repeatTimer = 0U;
        J1939Nm_Channels[ch].timeoutTimer = 0U;
        J1939Nm_Channels[ch].sleepTimer = 0U;
        J1939Nm_Channels[ch].claimTimer = 0U;
        J1939Nm_Channels[ch].networkRequested = FALSE;
        J1939Nm_Channels[ch].txPending = FALSE;
        J1939Nm_Channels[ch].address =
            (uint8)(J1939NM_DEFAULT_ADDRESS + ch);
        for (i = 0U; i < J1939NM_FRAME_LENGTH; ++i) {
            J1939Nm_Channels[ch].pdu[i] = 0U;
        }
    }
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

        J1939Nm_AddressClaimMain(ch);

        switch (nm->state) {
        case J1939NM_STATE_BUS_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = J1939NM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
                ComM_Nm_NetworkMode(ch);
            }
            break;

        case J1939NM_STATE_NORMAL:
            if (++nm->repeatTimer >= J1939NM_REPEAT_MESSAGE_TIME) {
                nm->repeatTimer = 0U;
                if (J1939Nm_SendFrame(ch,
                                      (PduIdType)(J1939NM_NM_PDU_BASE +
                                                  (PduIdType)ch),
                                      J1939NM_MSG_NM, nm->address) == E_OK) {
                    nm->txPending = TRUE;
                }
            }
            if (nm->networkRequested == TRUE) {
                nm->timeoutTimer = 0U;
            } else if (++nm->timeoutTimer >= J1939NM_TIMEOUT_TIME) {
                nm->state = J1939NM_STATE_READY_SLEEP;
                nm->sleepTimer = 0U;
                ComM_Nm_PrepareBusSleepMode(ch);
            } else {
                /* 保持 NORMAL。 */
            }
            break;

        case J1939NM_STATE_READY_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = J1939NM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
                ComM_Nm_NetworkMode(ch);
            } else if (++nm->sleepTimer >= J1939NM_WAIT_BUS_SLEEP_TIME) {
                nm->state = J1939NM_STATE_PREPARE_BUS_SLEEP;
            } else {
                /* 保持 READY_SLEEP。 */
            }
            break;

        case J1939NM_STATE_PREPARE_BUS_SLEEP:
            nm->state = J1939NM_STATE_BUS_SLEEP;
            nm->repeatTimer = 0U;
            nm->timeoutTimer = 0U;
            ComM_Nm_BusSleepMode(ch);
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

uint8 J1939Nm_GetState(uint8 channel)
{
    if (channel >= J1939NM_NUM_CHANNELS) {
        return J1939NM_STATE_BUS_SLEEP;
    }
    return J1939Nm_Channels[channel].state;
}

void J1939Nm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % J1939NM_NUM_CHANNELS);
    J1939Nm_ChannelType *nm;
    uint8 i;

    if ((J1939Nm_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < 2U)) {
        return;
    }

    nm = &J1939Nm_Channels[channel];
    for (i = 0U; (i < PduInfoPtr->SduLength) &&
                 (i < J1939NM_FRAME_LENGTH); ++i) {
        nm->pdu[i] = PduInfoPtr->SduDataPtr[i];
    }

    switch (nm->pdu[0]) {
    case J1939NM_MSG_NM:
        /* 对端 NM 报文：网络活动。 */
        nm->timeoutTimer = 0U;
        nm->repeatTimer = 0U;
        if (nm->state == J1939NM_STATE_BUS_SLEEP) {
            nm->state = J1939NM_STATE_NORMAL;
            ComM_Nm_NetworkMode(channel);
        }
        break;

    case J1939NM_MSG_ADDRESS_CLAIM:
        if (nm->pdu[1] == nm->address) {
            /* 地址冲突：放弃当前地址并重新声明。 */
            (void)J1939Nm_SendFrame(channel,
                                    (PduIdType)(J1939NM_AC_PDU_BASE +
                                                (PduIdType)channel),
                                    J1939NM_MSG_CANNOT_CLAIM,
                                    J1939NM_NULL_ADDRESS);
            nm->claimState = J1939NM_AC_CANNOT_CLAIM;
            nm->claimTimer = 0U;
            if (nm->address < J1939NM_MAX_ADDRESS) {
                ++nm->address;
            }
        }
        break;

    case J1939NM_MSG_CANNOT_CLAIM:
        if ((nm->pdu[1] == nm->address) &&
            (nm->claimState != J1939NM_AC_CANNOT_CLAIM)) {
            nm->claimState = J1939NM_AC_CANNOT_CLAIM;
            nm->claimTimer = 0U;
            if (nm->address < J1939NM_MAX_ADDRESS) {
                ++nm->address;
            }
        }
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
    if (channel >= J1939NM_NUM_CHANNELS) {
        return J1939NM_AC_NOT_CLAIMED;
    }
    return J1939Nm_Channels[channel].claimState;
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
