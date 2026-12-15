/**
 * @file    LinIf.c
 * @brief   LinIf 实现：PDU ↔ 帧 ID 映射 + 控制器模式 + 收发转发。
 */

#include "LinIf.h"
#include "Lin.h"
#include "PduR.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 LinIf_ChannelMode[LINIF_NUM_CHANNELS];
static boolean LinIf_TxPending[LINIF_NUM_PDUS];
static uint8 LinIf_SchedFrameIds[LINIF_NUM_CHANNELS][LINIF_SCHEDULE_ENTRIES];
static uint8 LinIf_SchedCount[LINIF_NUM_CHANNELS];
static uint8 LinIf_SchedCursor[LINIF_NUM_CHANNELS];
static uint16 LinIf_SchedPeriod[LINIF_NUM_CHANNELS];
static uint16 LinIf_SchedCounter[LINIF_NUM_CHANNELS];
static boolean LinIf_SchedActive[LINIF_NUM_CHANNELS];
static uint8 LinIf_SchedData[LINIF_MAX_DATA_LENGTH];
static boolean LinIf_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

void LinIf_Init(void)
{
    uint8 ch;
    PduIdType pdu;

    for (ch = 0U; ch < LINIF_NUM_CHANNELS; ++ch) {
        uint8 i;

        LinIf_ChannelMode[ch] = LINIF_CONTROLLER_MODE_STARTED;
        LinIf_SchedCount[ch] = 0U;
        LinIf_SchedCursor[ch] = 0U;
        LinIf_SchedPeriod[ch] = 1U;
        LinIf_SchedCounter[ch] = 0U;
        LinIf_SchedActive[ch] = FALSE;
        for (i = 0U; i < LINIF_SCHEDULE_ENTRIES; ++i) {
            LinIf_SchedFrameIds[ch][i] = 0U;
        }
    }
    for (pdu = 0U; pdu < LINIF_NUM_PDUS; ++pdu) {
        LinIf_TxPending[pdu] = FALSE;
    }
    for (ch = 0U; ch < LINIF_MAX_DATA_LENGTH; ++ch) {
        LinIf_SchedData[ch] = 0U;
    }
    LinIf_Initialized = TRUE;
}

Std_ReturnType LinIf_Transmit(PduIdType LinTxPduId,
                              const PduInfoType *PduInfoPtr)
{
    Std_ReturnType result;
    uint8 frameId;

    if ((LinIf_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINIF, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (LinTxPduId >= LINIF_NUM_PDUS) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINIF, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((PduInfoPtr->SduLength == 0U) ||
        (PduInfoPtr->SduLength > LINIF_MAX_DATA_LENGTH)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINIF, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (LinIf_ChannelMode[LINIF_PDU_CHANNEL] !=
        LINIF_CONTROLLER_MODE_STARTED) {
        return E_NOT_OK;
    }
    if (LinIf_TxPending[LinTxPduId] == TRUE) {
        return E_NOT_OK;
    }

    frameId = (uint8)(LINIF_FRAME_ID_BASE + LinTxPduId);
    result = Lin_SendFrame(LINIF_PDU_CHANNEL, frameId,
                           PduInfoPtr->SduDataPtr,
                           (uint8)PduInfoPtr->SduLength);
    if (result == E_OK) {
        LinIf_TxPending[LinTxPduId] = TRUE;
    }
    return result;
}

void LinIf_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if ((LinIf_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (RxPduId >= LINIF_NUM_PDUS)) {
        return;
    }

    PduR_LinIfRxIndication(RxPduId, PduInfoPtr);
}

void LinIf_TxConfirmation(PduIdType LinTxPduId)
{
    if ((LinIf_Initialized == FALSE) || (LinTxPduId >= LINIF_NUM_PDUS)) {
        return;
    }

    LinIf_TxPending[LinTxPduId] = FALSE;
}

Std_ReturnType LinIf_SetControllerMode(uint8 Channel, uint8 Mode)
{
    if (LinIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINIF, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Channel >= LINIF_NUM_CHANNELS) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINIF, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (Mode > LINIF_CONTROLLER_MODE_STARTED) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINIF, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }

    LinIf_ChannelMode[Channel] = Mode;
    if (Mode == LINIF_CONTROLLER_MODE_SLEEP) {
        /* 进入休眠时丢弃未发送帧的挂起标志。 */
        PduIdType pdu;

        for (pdu = 0U; pdu < LINIF_NUM_PDUS; ++pdu) {
            LinIf_TxPending[pdu] = FALSE;
        }
    }
    return E_OK;
}

uint8 LinIf_GetControllerMode(uint8 Channel)
{
    if (Channel >= LINIF_NUM_CHANNELS) {
        return LINIF_CONTROLLER_MODE_SLEEP;
    }
    return LinIf_ChannelMode[Channel];
}

Std_ReturnType LinIf_SetScheduleTable(uint8 Channel, const uint8 *frameIds,
                                      uint8 count, uint16 periodMs)
{
    uint16 period = (uint16)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;
    uint8 i;

    if (LinIf_Initialized == FALSE) {
        return E_NOT_OK;
    }
    if ((Channel >= LINIF_NUM_CHANNELS) || (frameIds == NULL_PTR) ||
        (count == 0U) || (count > LINIF_SCHEDULE_ENTRIES) ||
        (periodMs == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINIF, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (period == 0U) {
        period = 1U;
    }
    for (i = 0U; i < count; ++i) {
        LinIf_SchedFrameIds[Channel][i] = frameIds[i];
    }
    LinIf_SchedCount[Channel] = count;
    LinIf_SchedPeriod[Channel] =
        (uint16)((periodMs + period - 1U) / period);
    if (LinIf_SchedPeriod[Channel] == 0U) {
        LinIf_SchedPeriod[Channel] = 1U;
    }
    LinIf_SchedCursor[Channel] = 0U;
    LinIf_SchedCounter[Channel] = 0U;
    return E_OK;
}

Std_ReturnType LinIf_SetScheduleTableActive(uint8 Channel, boolean active)
{
    if ((LinIf_Initialized == FALSE) || (Channel >= LINIF_NUM_CHANNELS)) {
        return E_NOT_OK;
    }
    LinIf_SchedActive[Channel] = active;
    if (active == TRUE) {
        LinIf_SchedCursor[Channel] = 0U;
        LinIf_SchedCounter[Channel] = 0U;
    }
    return E_OK;
}

void LinIf_MainFunction(void)
{
    uint8 ch;

    if (LinIf_Initialized == FALSE) {
        return;
    }
    for (ch = 0U; ch < LINIF_NUM_CHANNELS; ++ch) {
        uint8 cursor;

        if ((LinIf_SchedActive[ch] == FALSE) ||
            (LinIf_SchedCount[ch] == 0U) ||
            (LinIf_ChannelMode[ch] !=
             LINIF_CONTROLLER_MODE_STARTED)) {
            continue;
        }
        ++LinIf_SchedCounter[ch];
        if (LinIf_SchedCounter[ch] < LinIf_SchedPeriod[ch]) {
            continue;
        }
        LinIf_SchedCounter[ch] = 0U;
        cursor = LinIf_SchedCursor[ch];
        if (Lin_SendFrame(ch, LinIf_SchedFrameIds[ch][cursor],
                          LinIf_SchedData, LINIF_MAX_DATA_LENGTH) == E_OK) {
            LinIf_SchedCursor[ch] =
                (uint8)((cursor + 1U) % LinIf_SchedCount[ch]);
        }
    }
}

void LinIf_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINIF, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_LINIF;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
