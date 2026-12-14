/**
 * @file    CanNm.c
 * @brief   CanNm 实现：NM 状态机 + PN 位向量。
 */

#include "CanNm.h"
#include "CanIf.h"
#include "ComM.h"
#include "Det.h"

#define CANNM_REPEAT_MESSAGE_TIME   ((uint16)50U)    /* 500ms / 10ms */
#define CANNM_TIMEOUT_TIME          ((uint16)200U)   /* 2000ms */
#define CANNM_WAIT_BUS_SLEEP_TIME   ((uint16)150U)   /* 1500ms */
#define CANNM_PDU_LENGTH            ((uint8)8U)
#define CANNM_PDU_NID_OFFSET        ((uint8)0U)
#define CANNM_PDU_CBV_OFFSET        ((uint8)1U)
#define CANNM_PDU_USER_OFFSET       ((uint8)2U)

typedef struct CanNm_ChannelType_tag {
    CanNm_StateType state;
    uint16 repeatTimer;
    uint16 timeoutTimer;
    uint16 sleepTimer;
    boolean networkRequested;
    uint32 pncVector;
    uint32 pncFilter;
    uint8 pdu[CANNM_PDU_LENGTH];
} CanNm_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static CanNm_ChannelType CanNm_Channels[CANNM_NUM_CHANNELS];
static boolean CanNm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/**
 * @brief  构造并发送 NM PDU。
 */
static void CanNm_SendPdu(uint8 channel)
{
    PduInfoType info;
    CanNm_ChannelType *nm = &CanNm_Channels[channel];

    nm->pdu[CANNM_PDU_NID_OFFSET] = (uint8)(0x40U + channel);
    nm->pdu[CANNM_PDU_CBV_OFFSET] = (uint8)(nm->networkRequested ? 0x01U : 0x00U);

    info.SduDataPtr = nm->pdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = CANNM_PDU_LENGTH;
    (void)CanIf_Transmit((PduIdType)(2U + channel), &info);
}

void CanNm_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < CANNM_NUM_CHANNELS; ++ch) {
        CanNm_Channels[ch].state = CANNM_STATE_BUS_SLEEP;
        CanNm_Channels[ch].repeatTimer = 0U;
        CanNm_Channels[ch].timeoutTimer = 0U;
        CanNm_Channels[ch].sleepTimer = 0U;
        CanNm_Channels[ch].networkRequested = FALSE;
        CanNm_Channels[ch].pncVector = 0UL;
        CanNm_Channels[ch].pncFilter = 0xFFFFFFFFUL;
        for (i = 0U; i < CANNM_PDU_LENGTH; ++i) {
            CanNm_Channels[ch].pdu[i] = 0U;
        }
    }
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

        switch (nm->state) {
        case CANNM_STATE_BUS_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = CANNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
                ComM_Nm_NetworkMode(ch);
            }
            break;

        case CANNM_STATE_NORMAL:
            if (++nm->repeatTimer >= CANNM_REPEAT_MESSAGE_TIME) {
                nm->repeatTimer = 0U;
                CanNm_SendPdu(ch);
            }
            if (nm->networkRequested == TRUE) {
                nm->timeoutTimer = 0U;
            } else if (++nm->timeoutTimer >= CANNM_TIMEOUT_TIME) {
                nm->state = CANNM_STATE_READY_SLEEP;
                nm->sleepTimer = 0U;
                ComM_Nm_PrepareBusSleepMode(ch);
            } else {
                /* 保持。 */
            }
            break;

        case CANNM_STATE_READY_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = CANNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
                ComM_Nm_NetworkMode(ch);
            } else if (++nm->sleepTimer >= CANNM_WAIT_BUS_SLEEP_TIME) {
                nm->state = CANNM_STATE_PREPARE_BUS_SLEEP;
            } else {
                /* 保持。 */
            }
            break;

        case CANNM_STATE_PREPARE_BUS_SLEEP:
            nm->state = CANNM_STATE_BUS_SLEEP;
            ComM_Nm_BusSleepMode(ch);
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

uint8 CanNm_GetState(uint8 channel)
{
    if (channel >= CANNM_NUM_CHANNELS) {
        return CANNM_STATE_BUS_SLEEP;
    }
    return CanNm_Channels[channel].state;
}

Std_ReturnType CanNm_GetPduData(uint8 channel, uint8 *data, uint8 *length)
{
    uint8 i;

    if ((channel >= CANNM_NUM_CHANNELS) || (data == NULL_PTR) ||
        (length == NULL_PTR)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < CANNM_PDU_LENGTH; ++i) {
        data[i] = CanNm_Channels[channel].pdu[i];
    }
    *length = CANNM_PDU_LENGTH;
    return E_OK;
}

Std_ReturnType CanNm_SetUserData(uint8 channel, const uint8 *data, uint8 length)
{
    uint8 i;

    if ((channel >= CANNM_NUM_CHANNELS) || (data == NULL_PTR) ||
        (length > (uint8)(CANNM_PDU_LENGTH - CANNM_PDU_USER_OFFSET))) {
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        CanNm_Channels[channel].pdu[CANNM_PDU_USER_OFFSET + i] = data[i];
    }
    return E_OK;
}

void CanNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % CANNM_NUM_CHANNELS);
    uint32 pnc;
    uint8 i;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        return;
    }

    for (i = 0U; (i < PduInfoPtr->SduLength) && (i < CANNM_PDU_LENGTH); ++i) {
        CanNm_Channels[channel].pdu[i] = PduInfoPtr->SduDataPtr[i];
    }

    pnc = ((uint32)CanNm_Channels[channel].pdu[2] << 24U) |
          ((uint32)CanNm_Channels[channel].pdu[3] << 16U) |
          ((uint32)CanNm_Channels[channel].pdu[4] << 8U) |
          (uint32)CanNm_Channels[channel].pdu[5];
    CanNm_Channels[channel].pncVector = pnc & CanNm_Channels[channel].pncFilter;

    CanNm_Channels[channel].timeoutTimer = 0U;
    if (CanNm_Channels[channel].state == CANNM_STATE_BUS_SLEEP) {
        CanNm_Channels[channel].state = CANNM_STATE_NORMAL;
    }
}

void CanNm_TxConfirmation(PduIdType TxPduId)
{
    (void)TxPduId;
}

uint32 CanNm_GetPncVector(uint8 channel)
{
    if (channel >= CANNM_NUM_CHANNELS) {
        return 0UL;
    }
    return CanNm_Channels[channel].pncVector;
}

Std_ReturnType CanNm_SetPncFilterMask(uint8 channel, uint32 mask)
{
    if (channel >= CANNM_NUM_CHANNELS) {
        return E_NOT_OK;
    }
    CanNm_Channels[channel].pncFilter = mask;
    return E_OK;
}

void CanNm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANNM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CANNM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
