/**
 * @file    EthIf.c
 * @brief   EthIf 实现：VLAN/优先级队列/帧映射 + 接收过滤分流 + 统计。
 */

#include "EthIf.h"
#include "PduR.h"
#include "Det.h"

/** @brief 每个 PDU 的链路配置。 */
typedef struct EthIf_PduConfigType_tag {
    uint16  EtherType;      /**< 以太网类型。 */
    uint8   Controller;     /**< 所属控制器。 */
    boolean RawFrame;       /**< TRUE 表示载荷已是完整帧。 */
    uint8   DefaultDstMac[6];
} EthIf_PduConfigType;

/** @brief 发送队列表项。 */
typedef struct EthIf_TxEntryType_tag {
    uint8     Data[ETH_MAX_FRAME_LEN];
    uint16    Length;
    PduIdType PduId;
    boolean   Occupied;
} EthIf_TxEntryType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/*
 * PDU 分配（绑定 Eth 控制器 0）：
 *   0 gPTP（EthTSyn）、1 IPv4（TcpIp）、2 ARP、3 IPv6；
 *   4..7 交换机端口原始帧（EthFw）。
 */
static const EthIf_PduConfigType EthIf_PduConfig[ETHIF_NUM_PDU] = {
    { 0x88F7U, 0U, FALSE, { 0x01U, 0x80U, 0xC2U, 0x00U, 0x00U, 0x0EU } },
    { 0x0800U, 0U, FALSE, { 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU } },
    { 0x0806U, 0U, FALSE, { 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU } },
    { 0x86DDU, 0U, FALSE, { 0x33U, 0x33U, 0x00U, 0x00U, 0x00U, 0x01U } },
    { 0x88CCU, 0U, TRUE,  { 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU } },
    { 0x88B5U, 0U, TRUE,  { 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU } },
    { 0x88B6U, 0U, TRUE,  { 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU } },
    { 0x8902U, 0U, TRUE,  { 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU, 0xFFU } }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static EthIf_RxHandlerType EthIf_RxHandler[ETHIF_NUM_PDU];
static EthIf_TxEntryType EthIf_TxQueues[ETH_NUM_CONTROLLER][ETHIF_TX_PRIORITIES]
                                       [ETHIF_TX_QUEUE_DEPTH];
static uint8 EthIf_TxHead[ETH_NUM_CONTROLLER][ETHIF_TX_PRIORITIES];
static uint8 EthIf_TxTail[ETH_NUM_CONTROLLER][ETHIF_TX_PRIORITIES];
static uint8 EthIf_TxCount[ETH_NUM_CONTROLLER][ETHIF_TX_PRIORITIES];
static EthIf_StatisticsType EthIf_Statistics[ETH_NUM_CONTROLLER];
static uint8 EthIf_TxBuild[ETH_MAX_FRAME_LEN];
static boolean EthIf_VlanEnable[ETH_NUM_CONTROLLER];
static uint16 EthIf_DefaultVlanId[ETH_NUM_CONTROLLER];
static uint8 EthIf_DefaultPcp[ETH_NUM_CONTROLLER];
static boolean EthIf_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  初始化队列与统计。
 */
static void EthIf_ResetController(uint8 controller)
{
    uint8 p;
    uint8 d;
    uint16 i;

    for (p = 0U; p < ETHIF_TX_PRIORITIES; ++p) {
        for (d = 0U; d < ETHIF_TX_QUEUE_DEPTH; ++d) {
            EthIf_TxQueues[controller][p][d].Occupied = FALSE;
            EthIf_TxQueues[controller][p][d].Length = 0U;
        }
        EthIf_TxHead[controller][p] = 0U;
        EthIf_TxTail[controller][p] = 0U;
        EthIf_TxCount[controller][p] = 0U;
    }
    EthIf_Statistics[controller].TxFrames = 0UL;
    EthIf_Statistics[controller].TxConfirmed = 0UL;
    EthIf_Statistics[controller].TxDropped = 0UL;
    EthIf_Statistics[controller].RxFrames = 0UL;
    EthIf_Statistics[controller].RxDropped = 0UL;
    EthIf_Statistics[controller].TxBytes = 0UL;
    EthIf_VlanEnable[controller] = FALSE;
    EthIf_DefaultVlanId[controller] = 1U;
    EthIf_DefaultPcp[controller] = 0U;
    for (i = 0U; i < ETH_MAX_FRAME_LEN; ++i) {
        EthIf_TxBuild[i] = 0U;
    }
}

void EthIf_Init(void)
{
    uint8 c;

    Eth_Init();
    for (c = 0U; c < ETH_NUM_CONTROLLER; ++c) {
        EthIf_ResetController(c);
    }
    EthIf_Initialized = TRUE;
}

boolean EthIf_IsInitialized(void)
{
    return EthIf_Initialized;
}

void EthIf_DeInit(void)
{
    EthIf_Initialized = FALSE;
    Eth_DeInit();
}

/**
 * @brief  将某优先级队列的帧送到 Eth 驱动。
 */
static void EthIf_DrainController(uint8 controller)
{
    int prio;
    uint8 count;
    EthIf_TxEntryType *entry;

    for (prio = (int)ETHIF_TX_PRIORITIES - 1; prio >= 0; --prio) {
        uint8 p = (uint8)prio;

        while (EthIf_TxCount[controller][p] > 0U) {
            entry = &EthIf_TxQueues[controller][p][EthIf_TxTail[controller][p]];
            if (entry->Occupied == FALSE) {
                EthIf_TxHead[controller][p] = 0U;
                EthIf_TxTail[controller][p] = 0U;
                EthIf_TxCount[controller][p] = 0U;
                break;
            }
            if (Eth_TransmitWithHandle(controller, p, entry->PduId,
                                       entry->Data,
                                       entry->Length) != E_OK) {
                break;
            }
            ++EthIf_Statistics[controller].TxFrames;
            EthIf_Statistics[controller].TxBytes += (uint32)entry->Length;
            entry->Occupied = FALSE;
            EthIf_TxTail[controller][p] =
                (uint8)((EthIf_TxTail[controller][p] + 1U) %
                        ETHIF_TX_QUEUE_DEPTH);
            count = (uint8)(EthIf_TxCount[controller][p] - 1U);
            EthIf_TxCount[controller][p] = count;
        }
    }
}

void EthIf_MainFunction(void)
{
    uint8 c;

    if (EthIf_Initialized == FALSE) {
        return;
    }
    for (c = 0U; c < ETH_NUM_CONTROLLER; ++c) {
        EthIf_DrainController(c);
    }
    Eth_MainFunction();
}

/**
 * @brief  入队一帧到指定控制器/优先级。
 */
static Std_ReturnType EthIf_EnqueueFrame(uint8 controller, uint8 priority,
                                         PduIdType pduId, const uint8 *frame,
                                         uint16 length)
{
    EthIf_TxEntryType *entry;
    uint16 i;

    if (priority >= ETHIF_TX_PRIORITIES) {
        priority = (uint8)(ETHIF_TX_PRIORITIES - 1U);
    }
    if (EthIf_TxCount[controller][priority] >= ETHIF_TX_QUEUE_DEPTH) {
        ++EthIf_Statistics[controller].TxDropped;
        return E_NOT_OK;
    }
    entry = &EthIf_TxQueues[controller][priority]
                             [EthIf_TxHead[controller][priority]];
    for (i = 0U; i < length; ++i) {
        entry->Data[i] = frame[i];
    }
    entry->Length = length;
    entry->PduId = pduId;
    entry->Occupied = TRUE;
    EthIf_TxHead[controller][priority] =
        (uint8)((EthIf_TxHead[controller][priority] + 1U) %
                ETHIF_TX_QUEUE_DEPTH);
    ++EthIf_TxCount[controller][priority];
    EthIf_DrainController(controller);
    return E_OK;
}

Std_ReturnType EthIf_TransmitEx(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr,
                                const uint8 *dstMac, uint16 vlanId, uint8 pcp)
{
    const EthIf_PduConfigType *config;
    uint8 controller;
    uint8 mac[6];
    uint8 i;
    uint16 frameLength;
    uint16 offset;
    uint16 effectiveVlan;
    uint8 effectivePcp;
    boolean insertVlan;
    Std_ReturnType ret;

    if (EthIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (TxPduId >= ETHIF_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    config = &EthIf_PduConfig[TxPduId];
    controller = config->Controller;
    if (controller >= ETH_NUM_CONTROLLER) {
        return E_NOT_OK;
    }

    if (config->RawFrame == TRUE) {
        if ((PduInfoPtr->SduLength < ETHIF_HEADER_LENGTH) ||
            (PduInfoPtr->SduLength > ETH_MAX_FRAME_LEN)) {
            BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT,
                           BSW_E_PARAM_LENGTH);
            return E_NOT_OK;
        }
        return EthIf_EnqueueFrame(controller, pcp, TxPduId,
                                  PduInfoPtr->SduDataPtr,
                                  PduInfoPtr->SduLength);
    }

    if (PduInfoPtr->SduLength > ETHIF_MAX_PAYLOAD) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if ((dstMac == NULL_PTR) && (vlanId == 0U) && (pcp == 0U) &&
        (EthIf_VlanEnable[controller] == TRUE)) {
        effectiveVlan = EthIf_DefaultVlanId[controller];
        effectivePcp = EthIf_DefaultPcp[controller];
        insertVlan = TRUE;
    } else {
        effectiveVlan = (vlanId == 0U && EthIf_VlanEnable[controller] == TRUE)
                            ? EthIf_DefaultVlanId[controller]
                            : vlanId;
        effectivePcp = pcp;
        insertVlan = ((effectiveVlan != 0U) ||
                      (EthIf_VlanEnable[controller] == TRUE)) ? TRUE : FALSE;
    }
    if (effectiveVlan > ETHIF_MAX_VLAN_ID) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    if (dstMac != NULL_PTR) {
        for (i = 0U; i < 6U; ++i) {
            EthIf_TxBuild[i] = dstMac[i];
        }
    } else {
        for (i = 0U; i < 6U; ++i) {
            EthIf_TxBuild[i] = config->DefaultDstMac[i];
        }
    }
    Eth_GetMacAddr(controller, mac);
    for (i = 0U; i < 6U; ++i) {
        EthIf_TxBuild[6U + i] = mac[i];
    }

    offset = ETHIF_HEADER_LENGTH;
    if (insertVlan == TRUE) {
        EthIf_TxBuild[12] = (uint8)(ETHIF_VLAN_TPID >> 8);
        EthIf_TxBuild[13] = (uint8)(ETHIF_VLAN_TPID & 0xFFU);
        EthIf_TxBuild[14] = (uint8)(((effectivePcp & 0x07U) << 5) |
                                    ((effectiveVlan >> 8) & 0x0FU));
        EthIf_TxBuild[15] = (uint8)(effectiveVlan & 0xFFU);
        EthIf_TxBuild[16] = (uint8)(config->EtherType >> 8);
        EthIf_TxBuild[17] = (uint8)(config->EtherType & 0xFFU);
        offset = (uint16)(ETHIF_HEADER_LENGTH + ETHIF_VLAN_TAG_LENGTH);
    } else {
        EthIf_TxBuild[12] = (uint8)(config->EtherType >> 8);
        EthIf_TxBuild[13] = (uint8)(config->EtherType & 0xFFU);
    }

    frameLength = (uint16)(offset + PduInfoPtr->SduLength);
    if (frameLength > ETH_MAX_FRAME_LEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    for (i = 0U; i < PduInfoPtr->SduLength; ++i) {
        EthIf_TxBuild[offset + i] = PduInfoPtr->SduDataPtr[i];
    }
    ret = EthIf_EnqueueFrame(controller, effectivePcp, TxPduId, EthIf_TxBuild,
                             frameLength);
    return ret;
}

Std_ReturnType EthIf_Transmit(PduIdType TxPduId,
                              const PduInfoType *PduInfoPtr)
{
    return EthIf_TransmitEx(TxPduId, PduInfoPtr, NULL_PTR, 0U, 0U);
}

void EthIf_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    PduInfoType payloadInfo;
    const EthIf_PduConfigType *config;
    PduIdType pduId;
    uint16 etherType;
    uint16 vlanId = 0U;
    uint16 offset = ETHIF_HEADER_LENGTH;
    boolean vlanTagged = FALSE;
    uint8 controller = (uint8)RxPduId;

    if (EthIf_Initialized == FALSE) {
        return;
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (controller >= ETH_NUM_CONTROLLER) {
        return;
    }
    if (PduInfoPtr->SduLength < ETHIF_HEADER_LENGTH) {
        ++EthIf_Statistics[controller].RxDropped;
        return;
    }

    etherType = (uint16)(((uint16)PduInfoPtr->SduDataPtr[12] << 8) |
                         (uint16)PduInfoPtr->SduDataPtr[13]);
    if ((etherType == ETHIF_VLAN_TPID) &&
        (PduInfoPtr->SduLength >=
         (uint16)(ETHIF_HEADER_LENGTH + ETHIF_VLAN_TAG_LENGTH))) {
        vlanTagged = TRUE;
        vlanId = (uint16)((((uint16)PduInfoPtr->SduDataPtr[14] & 0x0FU) << 8) |
                          (uint16)PduInfoPtr->SduDataPtr[15]);
        etherType = (uint16)(((uint16)PduInfoPtr->SduDataPtr[16] << 8) |
                             (uint16)PduInfoPtr->SduDataPtr[17]);
        offset = (uint16)(ETHIF_HEADER_LENGTH + ETHIF_VLAN_TAG_LENGTH);
        if ((EthIf_VlanEnable[controller] == TRUE) &&
            (vlanId != EthIf_DefaultVlanId[controller])) {
            ++EthIf_Statistics[controller].RxDropped;
            return;
        }
    } else if ((EthIf_VlanEnable[controller] == TRUE) &&
               (vlanTagged == FALSE)) {
        /* 未带标签：按默认 VLAN 接收。 */
        vlanId = EthIf_DefaultVlanId[controller];
    } else {
        /* 非 VLAN 帧。 */
    }
    (void)vlanId;

    for (pduId = 0U; pduId < ETHIF_NUM_PDU; ++pduId) {
        if (EthIf_PduConfig[pduId].EtherType == etherType) {
            break;
        }
    }
    if (pduId >= ETHIF_NUM_PDU) {
        ++EthIf_Statistics[controller].RxDropped;
        return;
    }
    config = &EthIf_PduConfig[pduId];

    ++EthIf_Statistics[controller].RxFrames;
    if (EthIf_RxHandler[pduId] != NULL_PTR) {
        if (config->RawFrame == TRUE) {
            EthIf_RxHandler[pduId](pduId, PduInfoPtr);
        } else {
            payloadInfo.SduDataPtr = &PduInfoPtr->SduDataPtr[offset];
            payloadInfo.SduMetaDataPtr = NULL_PTR;
            payloadInfo.SduLength =
                (PduLengthType)(PduInfoPtr->SduLength - offset);
            EthIf_RxHandler[pduId](pduId, &payloadInfo);
        }
    } else if (config->RawFrame == TRUE) {
        PduR_EthIfRxIndication(pduId, PduInfoPtr);
    } else {
        payloadInfo.SduDataPtr = &PduInfoPtr->SduDataPtr[offset];
        payloadInfo.SduMetaDataPtr = NULL_PTR;
        payloadInfo.SduLength =
            (PduLengthType)(PduInfoPtr->SduLength - offset);
        PduR_EthIfRxIndication(pduId, &payloadInfo);
    }
}

void EthIf_TxConfirmation(PduIdType TxPduId)
{
    uint8 c;

    if (TxPduId >= ETHIF_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_TX_CONFIRMATION,
                       BSW_E_PARAM_ID);
        return;
    }
    c = EthIf_PduConfig[TxPduId].Controller;
    if (c < ETH_NUM_CONTROLLER) {
        ++EthIf_Statistics[c].TxConfirmed;
    }
    PduR_EthIfTxConfirmation(TxPduId);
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

Std_ReturnType EthIf_GetControllerMode(uint8 ControllerId, uint8 *mode)
{
    if (ControllerId >= ETH_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    return Eth_GetControllerMode(ControllerId, mode);
}

boolean EthIf_GetLinkState(uint8 ControllerId)
{
    if (ControllerId >= ETH_NUM_CONTROLLER) {
        return FALSE;
    }
    return Eth_GetLinkState(ControllerId);
}

Std_ReturnType EthIf_SetVlanConfig(uint8 ControllerId, boolean enable,
                                   uint16 defaultVlanId)
{
    if (ControllerId >= ETH_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (defaultVlanId > ETHIF_MAX_VLAN_ID) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EthIf_VlanEnable[ControllerId] = enable;
    EthIf_DefaultVlanId[ControllerId] = defaultVlanId;
    return E_OK;
}

Std_ReturnType EthIf_GetVlanConfig(uint8 ControllerId, boolean *enable,
                                   uint16 *defaultVlanId)
{
    if ((ControllerId >= ETH_NUM_CONTROLLER) || (enable == NULL_PTR) ||
        (defaultVlanId == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *enable = EthIf_VlanEnable[ControllerId];
    *defaultVlanId = EthIf_DefaultVlanId[ControllerId];
    return E_OK;
}

Std_ReturnType EthIf_RegisterRxHandler(PduIdType RxPduId,
                                       EthIf_RxHandlerType handler)
{
    if (RxPduId >= ETHIF_NUM_PDU) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    EthIf_RxHandler[RxPduId] = handler;
    return E_OK;
}

Std_ReturnType EthIf_GetStatistics(uint8 ControllerId,
                                   EthIf_StatisticsType *stats)
{
    if (ControllerId >= ETH_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = EthIf_Statistics[ControllerId];
    return E_OK;
}

void EthIf_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHIF, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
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
