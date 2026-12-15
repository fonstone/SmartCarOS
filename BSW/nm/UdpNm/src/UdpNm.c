/**
 * @file    UdpNm.c
 * @brief   UdpNm 实现：NM 状态机 + PNC 位向量。
 */

#include "UdpNm.h"
#include "PduR.h"
#include "ComM.h"
#include "Det.h"

#define UDPNM_REPEAT_CYCLES     ((uint16)50U)
#define UDPNM_TIMEOUT_CYCLES    ((uint16)200U)
#define UDPNM_SLEEP_CYCLES      ((uint16)150U)
#define UDPNM_PDU_LENGTH        ((uint8)8U)

typedef struct UdpNm_ChannelType_tag {
    UdpNm_StateType state;
    uint16 repeatTimer;
    uint16 timeoutTimer;
    uint16 sleepTimer;
    boolean networkRequested;
    uint32 pncVector;
    uint32 pncFilter;
    uint8 pdu[UDPNM_PDU_LENGTH];
} UdpNm_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static UdpNm_ChannelType UdpNm_Channels[UDPNM_NUM_CHANNELS];
static boolean UdpNm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define UDPNM_WEAK  __attribute__((weak))
#else
#define UDPNM_WEAK
#endif

UDPNM_WEAK Std_ReturnType UdpNm_Hal_Transmit(uint8 channel, const uint8 *data,
                                             uint8 length)
{
    (void)channel;
    (void)data;
    (void)length;
    return E_OK;
}

/**
 * @brief  构造并发送 NM PDU。
 */
static void UdpNm_SendPdu(uint8 channel)
{
    UdpNm_ChannelType *nm = &UdpNm_Channels[channel];
    PduInfoType info;

    nm->pdu[0] = (uint8)(0x50U + channel);
    nm->pdu[1] = (uint8)(nm->networkRequested ? 0x01U : 0x00U);
    nm->pdu[2] = (uint8)(nm->pncVector >> 24U);
    nm->pdu[3] = (uint8)(nm->pncVector >> 16U);
    nm->pdu[4] = (uint8)(nm->pncVector >> 8U);
    nm->pdu[5] = (uint8)(nm->pncVector);

    info.SduDataPtr = nm->pdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = UDPNM_PDU_LENGTH;
    if (PduR_Transmit((PduIdType)(16U + channel), &info) != E_OK) {
        (void)UdpNm_Hal_Transmit(channel, nm->pdu, UDPNM_PDU_LENGTH);
    }
}

void UdpNm_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < UDPNM_NUM_CHANNELS; ++ch) {
        UdpNm_Channels[ch].state = UDPNM_STATE_BUS_SLEEP;
        UdpNm_Channels[ch].repeatTimer = 0U;
        UdpNm_Channels[ch].timeoutTimer = 0U;
        UdpNm_Channels[ch].sleepTimer = 0U;
        UdpNm_Channels[ch].networkRequested = FALSE;
        UdpNm_Channels[ch].pncVector = 0UL;
        UdpNm_Channels[ch].pncFilter = 0xFFFFFFFFUL;
        for (i = 0U; i < UDPNM_PDU_LENGTH; ++i) {
            UdpNm_Channels[ch].pdu[i] = 0U;
        }
    }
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

        switch (nm->state) {
        case UDPNM_STATE_BUS_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = UDPNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
            }
            break;

        case UDPNM_STATE_NORMAL:
            if (++nm->repeatTimer >= UDPNM_REPEAT_CYCLES) {
                nm->repeatTimer = 0U;
                UdpNm_SendPdu(ch);
            }
            if (nm->networkRequested == TRUE) {
                nm->timeoutTimer = 0U;
            } else if (++nm->timeoutTimer >= UDPNM_TIMEOUT_CYCLES) {
                nm->state = UDPNM_STATE_READY_SLEEP;
                nm->sleepTimer = 0U;
                nm->pncVector = 0UL;
            } else {
                /* 保持。 */
            }
            break;

        case UDPNM_STATE_READY_SLEEP:
            if (nm->networkRequested == TRUE) {
                nm->state = UDPNM_STATE_NORMAL;
                nm->repeatTimer = 0U;
                nm->timeoutTimer = 0U;
            } else if (++nm->sleepTimer >= UDPNM_SLEEP_CYCLES) {
                nm->state = UDPNM_STATE_PREPARE_BUS_SLEEP;
            } else {
                /* 保持。 */
            }
            break;

        case UDPNM_STATE_PREPARE_BUS_SLEEP:
            nm->state = UDPNM_STATE_BUS_SLEEP;
            break;

        default:
            nm->state = UDPNM_STATE_BUS_SLEEP;
            break;
        }
        aggregatePnc |= nm->pncVector;
    }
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

uint8 UdpNm_GetState(uint8 channel)
{
    if (channel >= UDPNM_NUM_CHANNELS) {
        return UDPNM_STATE_BUS_SLEEP;
    }
    return UdpNm_Channels[channel].state;
}

Std_ReturnType UdpNm_GetPduData(uint8 channel, uint8 *data, uint8 *length)
{
    uint8 i;

    if ((channel >= UDPNM_NUM_CHANNELS) || (data == NULL_PTR) ||
        (length == NULL_PTR)) {
        return E_NOT_OK;
    }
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
        (length > (uint8)(UDPNM_PDU_LENGTH - 2U))) {
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        UdpNm_Channels[channel].pdu[2U + i] = data[i];
    }
    return E_OK;
}

void UdpNm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 channel = (uint8)(RxPduId % UDPNM_NUM_CHANNELS);
    uint32 pnc;
    uint8 i;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < 6U)) {
        return;
    }

    for (i = 0U; (i < PduInfoPtr->SduLength) && (i < UDPNM_PDU_LENGTH); ++i) {
        UdpNm_Channels[channel].pdu[i] = PduInfoPtr->SduDataPtr[i];
    }

    pnc = ((uint32)UdpNm_Channels[channel].pdu[2] << 24U) |
          ((uint32)UdpNm_Channels[channel].pdu[3] << 16U) |
          ((uint32)UdpNm_Channels[channel].pdu[4] << 8U) |
          (uint32)UdpNm_Channels[channel].pdu[5];
    UdpNm_Channels[channel].pncVector = pnc & UdpNm_Channels[channel].pncFilter;

    UdpNm_Channels[channel].timeoutTimer = 0U;
    if (UdpNm_Channels[channel].state == UDPNM_STATE_BUS_SLEEP) {
        UdpNm_Channels[channel].state = UDPNM_STATE_NORMAL;
    }
}

void UdpNm_TxConfirmation(PduIdType TxPduId)
{
    (void)TxPduId;
}

uint32 UdpNm_GetPncVector(uint8 channel)
{
    if (channel >= UDPNM_NUM_CHANNELS) {
        return 0UL;
    }
    return UdpNm_Channels[channel].pncVector;
}

Std_ReturnType UdpNm_SetPncFilterMask(uint8 channel, uint32 mask)
{
    if (channel >= UDPNM_NUM_CHANNELS) {
        return E_NOT_OK;
    }
    UdpNm_Channels[channel].pncFilter = mask;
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
