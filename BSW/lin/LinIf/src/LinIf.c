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
        LinIf_ChannelMode[ch] = LINIF_CONTROLLER_MODE_STARTED;
    }
    for (pdu = 0U; pdu < LINIF_NUM_PDUS; ++pdu) {
        LinIf_TxPending[pdu] = FALSE;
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
