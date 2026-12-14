/**
 * @file    EthIf.c
 * @brief   EthIf 实现：PDU ↔ 以太网帧映射 + 按类型分流。
 */

#include "EthIf.h"
#include "PduR.h"
#include "Det.h"

/** @brief 每个 PDU 的链路配置。 */
typedef struct EthIf_PduConfigType_tag {
    uint16  EtherType;      /**< 以太网类型。 */
    uint8   Controller;     /**< 所属控制器。 */
    boolean RawFrame;       /**< TRUE 表示载荷已是完整帧。 */
} EthIf_PduConfigType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/*
 * PDU 分配（全部绑定 Eth 控制器 0）：
 *   0 gPTP（EthTSyn）、1 IPv4（SoAd）、2 ARP、3 IPv6；
 *   4..7 交换机端口原始帧（EthFw）。
 */
static const EthIf_PduConfigType EthIf_PduConfig[ETHIF_NUM_PDU] = {
    { 0x88F7U, 0U, FALSE },
    { 0x0800U, 0U, FALSE },
    { 0x0806U, 0U, FALSE },
    { 0x86DDU, 0U, FALSE },
    { 0x88CCU, 0U, TRUE },
    { 0x88B5U, 0U, TRUE },
    { 0x88B6U, 0U, TRUE },
    { 0x8902U, 0U, TRUE }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static EthIf_RxHandlerType EthIf_RxHandler[ETHIF_NUM_PDU];
static uint32 EthIf_TxCount[ETHIF_NUM_PDU];
static uint32 EthIf_TxConfirmed[ETHIF_NUM_PDU];
static uint32 EthIf_RxCount[ETHIF_NUM_PDU];
static uint32 EthIf_RxDropped;
static uint8 EthIf_TxBuffer[ETH_FRAME_SIZE];
static boolean EthIf_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

void EthIf_Init(void)
{
    PduIdType i;

    Eth_Init();
    for (i = 0U; i < ETHIF_NUM_PDU; ++i) {
        EthIf_TxCount[i] = 0UL;
        EthIf_TxConfirmed[i] = 0UL;
        EthIf_RxCount[i] = 0UL;
    }
    EthIf_RxDropped = 0UL;
    EthIf_Initialized = TRUE;
}

Std_ReturnType EthIf_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    const EthIf_PduConfigType *config;
    Std_ReturnType result;
    uint16 frameLength;
    uint16 i;
    uint8 mac[6];

    if (EthIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (TxPduId >= ETHIF_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    config = &EthIf_PduConfig[TxPduId];
    if (config->RawFrame == TRUE) {
        /* 原始帧：上层已组好完整帧，直接下发。 */
        if ((PduInfoPtr->SduLength < ETHIF_HEADER_LENGTH) ||
            (PduInfoPtr->SduLength > ETH_FRAME_SIZE)) {
            BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
            return E_NOT_OK;
        }
        result = Eth_Transmit(config->Controller, PduInfoPtr->SduDataPtr,
                              PduInfoPtr->SduLength);
    } else {
        if (PduInfoPtr->SduLength > ETHIF_MAX_PAYLOAD) {
            BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
            return E_NOT_OK;
        }

        /* 组帧：广播目的地址 + 控制器源地址 + 类型 + 载荷。 */
        for (i = 0U; i < 6U; ++i) {
            EthIf_TxBuffer[i] = 0xFFU;
        }
        Eth_GetMacAddr(config->Controller, mac);
        for (i = 0U; i < 6U; ++i) {
            EthIf_TxBuffer[6U + i] = mac[i];
        }
        EthIf_TxBuffer[12] = (uint8)(config->EtherType >> 8);
        EthIf_TxBuffer[13] = (uint8)(config->EtherType & 0x00FFU);
        for (i = 0U; i < PduInfoPtr->SduLength; ++i) {
            EthIf_TxBuffer[ETHIF_HEADER_LENGTH + i] = PduInfoPtr->SduDataPtr[i];
        }
        frameLength = (uint16)(ETHIF_HEADER_LENGTH + PduInfoPtr->SduLength);
        result = Eth_Transmit(config->Controller, EthIf_TxBuffer, frameLength);
    }

    if (result == E_OK) {
        ++EthIf_TxCount[TxPduId];
        /* 主机实现中驱动同步完成发送，立即给出确认。 */
        EthIf_TxConfirmation(TxPduId);
    }
    return result;
}

void EthIf_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    PduInfoType payloadInfo;
    PduIdType pduId;
    uint16 etherType;

    (void)RxPduId;  /* 控制器号仅用于诊断，分流依据是以太网类型。 */

    if (EthIf_Initialized == FALSE) {
        return;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduLength < ETHIF_HEADER_LENGTH) {
        ++EthIf_RxDropped;
        return;
    }

    etherType = (uint16)(((uint16)PduInfoPtr->SduDataPtr[12] << 8) |
                         (uint16)PduInfoPtr->SduDataPtr[13]);
    for (pduId = 0U; pduId < ETHIF_NUM_PDU; ++pduId) {
        if (EthIf_PduConfig[pduId].EtherType == etherType) {
            break;
        }
    }
    if (pduId >= ETHIF_NUM_PDU) {
        ++EthIf_RxDropped;
        return;
    }

    ++EthIf_RxCount[pduId];

    if (EthIf_RxHandler[pduId] != NULL_PTR) {
        /* 注册的处理函数收到完整帧，自行解析以太网头。 */
        EthIf_RxHandler[pduId](pduId, PduInfoPtr);
    } else if (EthIf_PduConfig[pduId].RawFrame == TRUE) {
        PduR_EthIfRxIndication(pduId, PduInfoPtr);
    } else {
        payloadInfo.SduDataPtr = &PduInfoPtr->SduDataPtr[ETHIF_HEADER_LENGTH];
        payloadInfo.SduMetaDataPtr = NULL_PTR;
        payloadInfo.SduLength =
            (PduLengthType)(PduInfoPtr->SduLength - ETHIF_HEADER_LENGTH);
        PduR_EthIfRxIndication(pduId, &payloadInfo);
    }
}

void EthIf_TxConfirmation(PduIdType TxPduId)
{
    if (TxPduId >= ETHIF_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TX_CONFIRMATION, BSW_E_PARAM_ID);
        return;
    }
    ++EthIf_TxConfirmed[TxPduId];
}

Std_ReturnType EthIf_SetControllerMode(uint8 ControllerId, uint8 mode)
{
    if (ControllerId >= ETH_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (mode > ETH_MODE_ACTIVE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }
    return Eth_SetControllerMode(ControllerId, mode);
}

Std_ReturnType EthIf_RegisterRxHandler(PduIdType RxPduId,
                                       EthIf_RxHandlerType handler)
{
    if (RxPduId >= ETHIF_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_RX_INDICATION, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    EthIf_RxHandler[RxPduId] = handler;
    return E_OK;
}

void EthIf_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_ETHIF;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
