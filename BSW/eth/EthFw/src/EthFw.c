/**
 * @file    EthFw.c
 * @brief   EthFw 实现：端口表 + MAC 学习 + 单播转发/泛洪。
 */

#include "EthFw.h"
#include "EthIf.h"
#include "Det.h"

/** @brief 无效端口。 */
#define ETHFW_PORT_INVALID          ((uint8)0xFFU)

/** @brief MAC 转发表项。 */
typedef struct EthFw_FdbEntryType_tag {
    uint8   Mac[ETHFW_MAC_LENGTH];
    uint8   Port;
    boolean Valid;
} EthFw_FdbEntryType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static EthFw_FdbEntryType EthFw_Fdb[ETHFW_FDB_SIZE];
static EthFw_PortStatisticsType EthFw_PortStats[ETHFW_NUM_PORTS];
static boolean EthFw_PortEnabled[ETHFW_NUM_PORTS];
static uint8 EthFw_FdbCursor;
static boolean EthFw_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  由 EthIf PDU 或直接端口号得到端口号，非法时返回 ETHFW_PORT_INVALID。
 */
static uint8 EthFw_PortOfPdu(PduIdType pduId)
{
    if (pduId < (PduIdType)ETHFW_NUM_PORTS) {
        return (uint8)pduId;    /* 直调/调试时允许直接给端口号。 */
    }
    if ((pduId >= ETHFW_ETHIF_PDU_BASE) &&
        (pduId < (PduIdType)(ETHFW_ETHIF_PDU_BASE + ETHFW_NUM_PORTS))) {
        return (uint8)(pduId - ETHFW_ETHIF_PDU_BASE);
    }
    return ETHFW_PORT_INVALID;
}

/**
 * @brief  比较两个 MAC 地址。
 */
static boolean EthFw_MacEquals(const uint8 *lhs, const uint8 *rhs)
{
    uint8 i;

    for (i = 0U; i < ETHFW_MAC_LENGTH; ++i) {
        if (lhs[i] != rhs[i]) {
            return FALSE;
        }
    }
    return TRUE;
}

/**
 * @brief  判断是否组播/广播地址。
 */
static boolean EthFw_IsMulticast(const uint8 *mac)
{
    return ((mac[0] & 0x01U) != 0U) ? TRUE : FALSE;
}

/**
 * @brief  在转发表中查找目的 MAC，未命中返回 ETHFW_PORT_INVALID。
 */
static uint8 EthFw_Lookup(const uint8 *mac)
{
    uint8 i;

    for (i = 0U; i < ETHFW_FDB_SIZE; ++i) {
        if ((EthFw_Fdb[i].Valid == TRUE) &&
            (EthFw_MacEquals(EthFw_Fdb[i].Mac, mac) == TRUE)) {
            return EthFw_Fdb[i].Port;
        }
    }
    return ETHFW_PORT_INVALID;
}

/**
 * @brief  学习源 MAC：更新已有表项或占用下一个表项。
 */
static void EthFw_Learn(const uint8 *mac, uint8 port)
{
    uint8 i;
    EthFw_FdbEntryType *entry;

    if (EthFw_IsMulticast(mac) == TRUE) {
        return;
    }

    for (i = 0U; i < ETHFW_FDB_SIZE; ++i) {
        if ((EthFw_Fdb[i].Valid == TRUE) &&
            (EthFw_MacEquals(EthFw_Fdb[i].Mac, mac) == TRUE)) {
            EthFw_Fdb[i].Port = port;
            return;
        }
    }

    entry = &EthFw_Fdb[EthFw_FdbCursor];
    for (i = 0U; i < ETHFW_MAC_LENGTH; ++i) {
        entry->Mac[i] = mac[i];
    }
    entry->Port = port;
    entry->Valid = TRUE;
    EthFw_FdbCursor = (uint8)((EthFw_FdbCursor + 1U) % ETHFW_FDB_SIZE);
}

/**
 * @brief  向指定端口发送一帧。
 */
static Std_ReturnType EthFw_Forward(uint8 port, const PduInfoType *frameInfo)
{
    PduInfoType info;

    if ((port >= ETHFW_NUM_PORTS) || (EthFw_PortEnabled[port] == FALSE)) {
        return E_NOT_OK;
    }

    info.SduDataPtr = frameInfo->SduDataPtr;
    info.SduMetaDataPtr = frameInfo->SduMetaDataPtr;
    info.SduLength = frameInfo->SduLength;

    if (EthIf_Transmit((PduIdType)(ETHFW_ETHIF_PDU_BASE + port), &info) != E_OK) {
        return E_NOT_OK;
    }

    ++EthFw_PortStats[port].TxFrames;
    ++EthFw_PortStats[port].Forwarded;
    return E_OK;
}

/**
 * @brief  向除入口外的所有使能端口泛洪。
 */
static void EthFw_Flood(uint8 ingress, const PduInfoType *frameInfo)
{
    uint8 port;

    for (port = 0U; port < ETHFW_NUM_PORTS; ++port) {
        if ((port != ingress) && (EthFw_PortEnabled[port] == TRUE)) {
            (void)EthFw_Forward(port, frameInfo);
        }
    }
}

void EthFw_Init(void)
{
    uint8 i;
    PduIdType pduId;

    EthIf_Init();

    for (i = 0U; i < ETHFW_FDB_SIZE; ++i) {
        EthFw_Fdb[i].Valid = FALSE;
        EthFw_Fdb[i].Port = ETHFW_PORT_INVALID;
    }
    for (i = 0U; i < ETHFW_NUM_PORTS; ++i) {
        EthFw_PortEnabled[i] = TRUE;
        EthFw_PortStats[i].RxFrames = 0UL;
        EthFw_PortStats[i].TxFrames = 0UL;
        EthFw_PortStats[i].RxDropped = 0UL;
        EthFw_PortStats[i].Forwarded = 0UL;
    }
    EthFw_FdbCursor = 0U;
    EthFw_Initialized = TRUE;

    for (i = 0U; i < ETHFW_NUM_PORTS; ++i) {
        pduId = (PduIdType)(ETHFW_ETHIF_PDU_BASE + i);
        (void)EthIf_RegisterRxHandler(pduId, EthFw_RxIndication);
    }
}

Std_ReturnType EthFw_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 port;

    if (EthFw_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((PduInfoPtr->SduLength < ETHFW_MIN_FRAME_LENGTH) ||
        (PduInfoPtr->SduLength > ETH_FRAME_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    port = EthFw_PortOfPdu(TxPduId);
    if ((port >= ETHFW_NUM_PORTS) || (EthFw_PortEnabled[port] == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    return EthFw_Forward(port, PduInfoPtr);
}

void EthFw_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    const uint8 *frame;
    uint8 ingress;
    uint8 egress;

    if (EthFw_Initialized == FALSE) {
        return;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }

    ingress = EthFw_PortOfPdu(RxPduId);
    if (ingress >= ETHFW_NUM_PORTS) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_RX_INDICATION, BSW_E_PARAM_ID);
        return;
    }

    ++EthFw_PortStats[ingress].RxFrames;

    if (PduInfoPtr->SduLength < ETHFW_MIN_FRAME_LENGTH) {
        ++EthFw_PortStats[ingress].RxDropped;
        return;
    }

    frame = PduInfoPtr->SduDataPtr;

    /* 源 MAC = 帧偏移 6，目的 MAC = 帧偏移 0。 */
    EthFw_Learn(&frame[6], ingress);

    if (EthFw_IsMulticast(frame) == TRUE) {
        EthFw_Flood(ingress, PduInfoPtr);
        return;
    }

    egress = EthFw_Lookup(frame);
    if (egress >= ETHFW_NUM_PORTS) {
        EthFw_Flood(ingress, PduInfoPtr);
        return;
    }
    if (egress == ingress) {
        /* 目的端口即入口端口：过滤，避免回环。 */
        ++EthFw_PortStats[ingress].RxDropped;
        return;
    }

    (void)EthFw_Forward(egress, PduInfoPtr);
}

Std_ReturnType EthFw_SetPortState(uint8 port, boolean enabled)
{
    if (port >= ETHFW_NUM_PORTS) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    EthFw_PortEnabled[port] = enabled;
    return E_OK;
}

Std_ReturnType EthFw_GetPortStatistics(uint8 port,
                                       EthFw_PortStatisticsType *stats)
{
    if (port >= ETHFW_NUM_PORTS) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = EthFw_PortStats[port];
    return E_OK;
}

void EthFw_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHFW, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_ETHFW;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
