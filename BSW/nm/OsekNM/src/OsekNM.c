/**
 * @file    OsekNM.c
 * @brief   OsekNM 实现：环报文 + NM 状态机。
 */

#include "OsekNM.h"
#include "CanIf.h"
#include "Det.h"

#define OSEKNM_REPEAT_MESSAGE_TIME  ((uint16)50U)    /* 500ms / 10ms */
#define OSEKNM_TIMEOUT_TIME         ((uint16)200U)   /* 2000ms */
#define OSEKNM_WAIT_BUS_SLEEP_TIME  ((uint16)150U)   /* 1500ms */

typedef struct OsekNM_ChannelType_tag {
    OsekNM_StateType state;
    uint16           repeatTimer;
    uint16           timeoutTimer;
    uint16           sleepTimer;
    boolean          networkRequested;
    boolean          ringMessage;
    uint8            pdu[OSEKNM_FRAME_LENGTH];
} OsekNM_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static OsekNM_ChannelType OsekNM_Channels[OSEKNM_NUM_CHANNELS];
static boolean OsekNM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  发送一帧 NM 环报文。
 */
static void OsekNM_SendRing(uint8 channel)
{
    OsekNM_ChannelType *nm = &OsekNM_Channels[channel];
    PduInfoType info;
    PduIdType pduId = (PduIdType)(OSEKNM_NM_PDU_BASE + (PduIdType)channel);
    uint8 i;

    nm->pdu[0] = (uint8)(OSEKNM_NODE_ID_BASE + channel);
    nm->pdu[1] = (nm->networkRequested == TRUE) ? (uint8)0x01U : (uint8)0x00U;
    for (i = 2U; i < OSEKNM_FRAME_LENGTH; ++i) {
        nm->pdu[i] = 0U;
    }

    info.SduDataPtr = nm->pdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)OSEKNM_FRAME_LENGTH;
    (void)CanIf_Transmit(pduId, &info);
}

void OsekNM_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < OSEKNM_NUM_CHANNELS; ++ch) {
        OsekNM_Channels[ch].state = OSEKNM_STATE_BUS_SLEEP;
        OsekNM_Channels[ch].repeatTimer = 0U;
        OsekNM_Channels[ch].timeoutTimer = 0U;
        OsekNM_Channels[ch].sleepTimer = 0U;
        OsekNM_Channels[ch].networkRequested = FALSE;
        OsekNM_Channels[ch].ringMessage = FALSE;
        for (i = 0U; i < OSEKNM_FRAME_LENGTH; ++i) {
            OsekNM_Channels[ch].pdu[i] = 0U;
        }
    }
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
                (nm->ringMessage == TRUE)) {
                nm->state = OSEKNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
            }
            break;

        case OSEKNM_STATE_NORMAL:
            if (++nm->repeatTimer >= OSEKNM_REPEAT_MESSAGE_TIME) {
                nm->repeatTimer = 0U;
                OsekNM_SendRing(ch);
            }
            if ((nm->networkRequested == TRUE) ||
                (nm->ringMessage == TRUE)) {
                nm->timeoutTimer = 0U;
            } else if (++nm->timeoutTimer >= OSEKNM_TIMEOUT_TIME) {
                nm->state = OSEKNM_STATE_READY_SLEEP;
                nm->sleepTimer = 0U;
            } else {
                /* 保持 NORMAL。 */
            }
            break;

        case OSEKNM_STATE_READY_SLEEP:
            if ((nm->networkRequested == TRUE) ||
                (nm->ringMessage == TRUE)) {
                nm->state = OSEKNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
            } else if (++nm->sleepTimer >= OSEKNM_WAIT_BUS_SLEEP_TIME) {
                nm->state = OSEKNM_STATE_PREPARE_BUS_SLEEP;
            } else {
                /* 保持 READY_SLEEP。 */
            }
            break;

        case OSEKNM_STATE_PREPARE_BUS_SLEEP:
            nm->state = OSEKNM_STATE_BUS_SLEEP;
            nm->repeatTimer = 0U;
            nm->timeoutTimer = 0U;
            nm->ringMessage = FALSE;
            break;

        default:
            nm->state = OSEKNM_STATE_OFF;
            break;
        }

        /* 环报文只在本周期有效，处理完即清除。 */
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

uint8 OsekNM_GetState(uint8 channel)
{
    if ((OsekNM_Initialized == FALSE) ||
        (channel >= OSEKNM_NUM_CHANNELS)) {
        return OSEKNM_STATE_OFF;
    }
    return OsekNM_Channels[channel].state;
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

    /* 收到环报文：刷新活动计时。 */
    nm->ringMessage = TRUE;
    nm->timeoutTimer = 0U;
    if ((nm->state == OSEKNM_STATE_BUS_SLEEP) ||
        (nm->state == OSEKNM_STATE_OFF)) {
        nm->state = OSEKNM_STATE_NORMAL;
        nm->repeatTimer = 0U;
    }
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
