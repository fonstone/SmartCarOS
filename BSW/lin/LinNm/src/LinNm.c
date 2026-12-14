/**
 * @file    LinNm.c
 * @brief   LinNm 实现：NM 状态机 + 周期 NM 报文 + ComM 通知。
 */

#include "LinNm.h"
#include "LinIf.h"
#include "ComM.h"
#include "Det.h"

#define LINNM_REPEAT_MESSAGE_TIME   ((uint16)50U)    /* 500ms / 10ms */
#define LINNM_TIMEOUT_TIME          ((uint16)200U)   /* 2000ms */
#define LINNM_WAIT_BUS_SLEEP_TIME   ((uint16)150U)   /* 1500ms */
#define LINNM_NID_BASE              ((uint8)0x40U)
#define LINNM_CBV_REQUESTED         ((uint8)0x01U)

typedef struct LinNm_ChannelType_tag {
    LinNm_StateType state;
    uint16          repeatTimer;
    uint16          timeoutTimer;
    uint16          sleepTimer;
    boolean         networkRequested;
    boolean         txPending;
    uint8           pdu[LINNM_NM_PDU_LENGTH];
} LinNm_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static LinNm_ChannelType LinNm_Channels[LINNM_NUM_CHANNELS];
static boolean LinNm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  构造并发送一帧 NM 报文。
 */
static void LinNm_SendPdu(uint8 channel)
{
    LinNm_ChannelType *nm = &LinNm_Channels[channel];
    PduInfoType info;
    uint8 i;

    nm->pdu[0] = (uint8)(LINNM_NID_BASE + channel);
    nm->pdu[1] = (uint8)((nm->networkRequested == TRUE)
                             ? LINNM_CBV_REQUESTED
                             : 0U);
    for (i = 2U; i < LINNM_NM_PDU_LENGTH; ++i) {
        nm->pdu[i] = 0U;
    }

    info.SduDataPtr = nm->pdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)LINNM_NM_PDU_LENGTH;

    if (LinIf_Transmit(LINNM_NM_PDU_ID, &info) == E_OK) {
        nm->txPending = TRUE;
    }
}

void LinNm_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < LINNM_NUM_CHANNELS; ++ch) {
        LinNm_Channels[ch].state = LINNM_STATE_BUS_SLEEP;
        LinNm_Channels[ch].repeatTimer = 0U;
        LinNm_Channels[ch].timeoutTimer = 0U;
        LinNm_Channels[ch].sleepTimer = 0U;
        LinNm_Channels[ch].networkRequested = FALSE;
        LinNm_Channels[ch].txPending = FALSE;
        for (i = 0U; i < LINNM_NM_PDU_LENGTH; ++i) {
            LinNm_Channels[ch].pdu[i] = 0U;
        }
    }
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

        switch (nm->state) {
        case LINNM_STATE_BUS_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = LINNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
                ComM_Nm_NetworkMode(LINNM_COMM_CHANNEL);
            }
            break;

        case LINNM_STATE_NORMAL:
            if (++nm->repeatTimer >= LINNM_REPEAT_MESSAGE_TIME) {
                nm->repeatTimer = 0U;
                LinNm_SendPdu(ch);
            }
            if (nm->networkRequested == TRUE) {
                nm->timeoutTimer = 0U;
            } else if (++nm->timeoutTimer >= LINNM_TIMEOUT_TIME) {
                nm->state = LINNM_STATE_READY_SLEEP;
                nm->sleepTimer = 0U;
                ComM_Nm_PrepareBusSleepMode(LINNM_COMM_CHANNEL);
            } else {
                /* 保持 NORMAL。 */
            }
            break;

        case LINNM_STATE_READY_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = LINNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
                ComM_Nm_NetworkMode(LINNM_COMM_CHANNEL);
            } else if (++nm->sleepTimer >= LINNM_WAIT_BUS_SLEEP_TIME) {
                nm->state = LINNM_STATE_PREPARE_BUS_SLEEP;
            } else {
                /* 保持 READY_SLEEP。 */
            }
            break;

        case LINNM_STATE_PREPARE_BUS_SLEEP:
            nm->state = LINNM_STATE_BUS_SLEEP;
            nm->repeatTimer = 0U;
            nm->timeoutTimer = 0U;
            ComM_Nm_BusSleepMode(LINNM_COMM_CHANNEL);
            break;

        default:
            nm->state = LINNM_STATE_BUS_SLEEP;
            break;
        }
    }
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

uint8 LinNm_GetState(uint8 channel)
{
    if (channel >= LINNM_NUM_CHANNELS) {
        return LINNM_STATE_BUS_SLEEP;
    }
    return LinNm_Channels[channel].state;
}

void LinNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % LINNM_NUM_CHANNELS);
    LinNm_ChannelType *nm;
    uint8 i;

    if ((LinNm_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength == 0U)) {
        return;
    }

    nm = &LinNm_Channels[channel];
    for (i = 0U; (i < PduInfoPtr->SduLength) && (i < LINNM_NM_PDU_LENGTH);
         ++i) {
        nm->pdu[i] = PduInfoPtr->SduDataPtr[i];
    }

    /* 收到 NM 报文即视为网络活动。 */
    nm->timeoutTimer = 0U;
    nm->repeatTimer = 0U;
    if (nm->state == LINNM_STATE_BUS_SLEEP) {
        nm->state = LINNM_STATE_NORMAL;
        ComM_Nm_NetworkMode(LINNM_COMM_CHANNEL);
    }
}

void LinNm_TxConfirmation(PduIdType TxPduId)
{
    uint8 channel = (uint8)(TxPduId % LINNM_NUM_CHANNELS);

    if ((LinNm_Initialized == FALSE) || (TxPduId != LINNM_NM_PDU_ID)) {
        return;
    }

    LinNm_Channels[channel].txPending = FALSE;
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
