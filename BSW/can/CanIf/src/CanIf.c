/**
 * @file    CanIf.c
 * @brief   CanIf 实现：PDU ↔ HOH 映射 + 模式管理。
 */

#include "CanIf.h"
#include "PduR.h"
#include "Det.h"

#define CANIF_NUM_TXPDU     ((PduIdType)BSW_CFG_CANIF_MAX_TXPDU)
#define CANIF_NUM_RXPDU     ((PduIdType)BSW_CFG_CANIF_MAX_RXPDU)
#define CANIF_NUM_CONTROLLER ((uint8)BSW_CFG_CAN_MAX_CONTROLLER)

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/* TX PDU 0..7 → HOH 0..7；RX PDU 0..3 → HOH 16..19。 */
static const Can_HwHandleType CanIf_TxHoh[8] = { 0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U };
static const Can_HwHandleType CanIf_RxHoh[4] = { 16U, 17U, 18U, 19U };
static const Can_IdType CanIf_RxCanId[4] = { 0x200U, 0x201U, 0x202U, 0x203U };

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static CanIf_PduModeType CanIf_PduMode[CANIF_NUM_CONTROLLER];
static boolean CanIf_TxPending[8];
static boolean CanIf_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

void CanIf_Init(void)
{
    uint8 c;
    uint8 i;

    for (c = 0U; c < CANIF_NUM_CONTROLLER; ++c) {
        CanIf_PduMode[c] = CANIF_ONLINE;
    }
    for (i = 0U; i < 8U; ++i) {
        CanIf_TxPending[i] = FALSE;
    }
    CanIf_Initialized = TRUE;
}

void CanIf_DeInit(void)
{
    CanIf_Initialized = FALSE;
}

boolean CanIf_IsInitialized(void)
{
    return CanIf_Initialized;
}

Std_ReturnType CanIf_Transmit(PduIdType CanTxPduId, const PduInfoType *PduInfoPtr)
{
    Can_PduType pdu;
    uint16 i;

    if ((CanIf_Initialized == FALSE) || (PduInfoPtr == NULL_PTR) ||
        (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANIF, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((CanTxPduId >= 8U) || (PduInfoPtr->SduLength > 8U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANIF, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (CanIf_PduMode[0] < CANIF_TX_ONLINE) {
        return E_NOT_OK;
    }

    pdu.id = CanIf_RxCanId[0]; /* 运行时被 Can_Write 按 HOH 覆盖 */
    pdu.length = (uint8)PduInfoPtr->SduLength;
    pdu.extended = FALSE;
    pdu.remote = FALSE;
    for (i = 0U; i < pdu.length; ++i) {
        pdu.data[i] = PduInfoPtr->SduDataPtr[i];
    }

    if (Can_Write(CanIf_TxHoh[CanTxPduId], &pdu) != CAN_OK) {
        return E_NOT_OK;
    }
    CanIf_TxPending[CanTxPduId] = TRUE;
    return E_OK;
}

Std_ReturnType CanIf_CancelTx(PduIdType CanTxPduId)
{
    if ((CanIf_Initialized == FALSE) || (CanTxPduId >= 8U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANIF, BSW_API_CANCEL_TRANSMIT,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (CanIf_TxPending[CanTxPduId] == FALSE) {
        return E_NOT_OK;
    }
    (void)Can_CancelTx(CanIf_TxHoh[CanTxPduId]);
    CanIf_TxPending[CanTxPduId] = FALSE;
    return E_OK;
}

void CanIf_RxIndication(Can_HwHandleType Hoh, const PduInfoType *PduInfoPtr)
{
    uint8 i;

    if ((PduInfoPtr == NULL_PTR) || (CanIf_Initialized == FALSE)) {
        return;
    }

    for (i = 0U; i < 4U; ++i) {
        if (CanIf_RxHoh[i] == Hoh) {
            PduR_CanIfRxIndication((PduIdType)(4U + i), PduInfoPtr);
            return;
        }
    }
}

void CanIf_TxConfirmation(PduIdType CanTxPduId)
{
    if ((CanTxPduId < 8U) && (CanIf_Initialized == TRUE)) {
        CanIf_TxPending[CanTxPduId] = FALSE;
        PduR_CanIfTxConfirmation(CanTxPduId, NTFRSLT_OK);
    }
}

Std_ReturnType CanIf_SetControllerMode(uint8 ControllerId,
                                       Can_ControllerModeType mode)
{
    if (ControllerId >= CANIF_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANIF, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    return (Can_SetControllerMode(ControllerId, mode) == CAN_OK) ? E_OK : E_NOT_OK;
}

Can_ControllerModeType CanIf_GetControllerMode(uint8 ControllerId)
{
    return Can_GetControllerMode(ControllerId);
}

Std_ReturnType CanIf_SetPduMode(uint8 ControllerId, CanIf_PduModeType mode)
{
    if ((ControllerId >= CANIF_NUM_CONTROLLER) || (mode > CANIF_ONLINE)) {
        return E_NOT_OK;
    }
    CanIf_PduMode[ControllerId] = mode;
    return E_OK;
}

CanIf_PduModeType CanIf_GetPduMode(uint8 ControllerId)
{
    if (ControllerId >= CANIF_NUM_CONTROLLER) {
        return CANIF_OFFLINE;
    }
    return CanIf_PduMode[ControllerId];
}

void CanIf_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANIF, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CANIF;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
