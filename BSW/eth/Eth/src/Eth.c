/**
 * @file    Eth.c
 * @brief   Eth 实现：优先级发送环 + 控制器模式/链路 + 接收轮询 + HAL 弱符号。
 */

#include "Eth.h"
#include "EthIf.h"
#include "Det.h"

#if defined(__GNUC__)
#define ETH_WEAK    __attribute__((weak))
#else
#define ETH_WEAK
#endif

/** @brief 发送环表项。 */
typedef struct Eth_TxRingEntryType_tag {
    uint8   Data[ETH_MAX_FRAME_LEN];
    uint16  Length;
    uint32  Order;
    PduIdType Handle;
    uint8   Priority;
    boolean HasHandle;
    boolean Used;
} Eth_TxRingEntryType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Eth_TxRingEntryType Eth_TxRing[ETH_NUM_CONTROLLER][ETH_TX_RING_SIZE];
static uint8 Eth_TxCount[ETH_NUM_CONTROLLER];
static uint32 Eth_TxNextOrder[ETH_NUM_CONTROLLER];
static Eth_ModeType Eth_ControllerMode[ETH_NUM_CONTROLLER];
static Eth_StatisticsType Eth_Statistics[ETH_NUM_CONTROLLER];
static uint8 Eth_RxBuffer[ETH_MAX_FRAME_LEN];
static boolean Eth_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

ETH_WEAK Std_ReturnType Eth_Hal_Transmit(uint8 controller, const uint8 *data,
                                         uint16 len)
{
    (void)controller;
    (void)data;
    (void)len;
    return E_OK;
}

ETH_WEAK void Eth_Hal_GetMacAddr(uint8 controller, uint8 *mac)
{
    if (mac == NULL_PTR) {
        return;
    }
    mac[0] = 0x02U;
    mac[1] = 0x00U;
    mac[2] = 0x00U;
    mac[3] = 0x00U;
    mac[4] = 0x00U;
    mac[5] = (uint8)(controller + 1U);
}

ETH_WEAK boolean Eth_Hal_Receive(uint8 controller, uint8 *data, uint16 *len)
{
    (void)controller;
    (void)data;
    (void)len;
    return FALSE;
}

ETH_WEAK boolean Eth_Hal_GetLinkState(uint8 controller)
{
    (void)controller;
    return TRUE;
}

ETH_WEAK Std_ReturnType Eth_Hal_SetControllerMode(uint8 controller, uint8 mode)
{
    (void)controller;
    (void)mode;
    return E_OK;
}

static void Eth_FlushTxRing(uint8 controller)
{
    uint8 i;

    for (i = 0U; i < ETH_TX_RING_SIZE; ++i) {
        Eth_TxRing[controller][i].Used = FALSE;
        Eth_TxRing[controller][i].Length = 0U;
        Eth_TxRing[controller][i].Priority = 0U;
        Eth_TxRing[controller][i].Order = 0UL;
        Eth_TxRing[controller][i].HasHandle = FALSE;
    }
    Eth_TxCount[controller] = 0U;
    Eth_TxNextOrder[controller] = 0UL;
}

void Eth_Init(void)
{
    uint8 c;

    for (c = 0U; c < ETH_NUM_CONTROLLER; ++c) {
        Eth_FlushTxRing(c);
        Eth_ControllerMode[c] = ETH_MODE_ACTIVE;
        Eth_Statistics[c].TxFrames = 0UL;
        Eth_Statistics[c].TxDropped = 0UL;
        Eth_Statistics[c].RxFrames = 0UL;
        Eth_Statistics[c].RxDiscarded = 0UL;
        Eth_Statistics[c].TxBytes = 0UL;
        Eth_Statistics[c].RxBytes = 0UL;
        (void)Eth_Hal_SetControllerMode(c, ETH_MODE_ACTIVE);
    }
    Eth_Initialized = TRUE;
}

void Eth_DeInit(void)
{
    uint8 c;

    for (c = 0U; c < ETH_NUM_CONTROLLER; ++c) {
        Eth_FlushTxRing(c);
        (void)Eth_Hal_SetControllerMode(c, ETH_MODE_DOWN);
        Eth_ControllerMode[c] = ETH_MODE_DOWN;
    }
    Eth_Initialized = FALSE;
}

/**
 * @brief  从环中选择优先级最高且最早入队的待发帧下标。
 */
static boolean Eth_SelectTxIndex(uint8 controller, uint8 *index)
{
    uint8 i;
    uint8 bestIdx = 0U;
    uint8 bestPriority = 0U;
    uint32 bestOrder = 0UL;
    boolean found = FALSE;

    for (i = 0U; i < ETH_TX_RING_SIZE; ++i) {
        if (Eth_TxRing[controller][i].Used == FALSE) {
            continue;
        }
        if ((found == FALSE) ||
            (Eth_TxRing[controller][i].Priority > bestPriority) ||
            ((Eth_TxRing[controller][i].Priority == bestPriority) &&
             (Eth_TxRing[controller][i].Order < bestOrder))) {
            found = TRUE;
            bestIdx = i;
            bestPriority = Eth_TxRing[controller][i].Priority;
            bestOrder = Eth_TxRing[controller][i].Order;
        }
    }
    if (found == TRUE) {
        *index = bestIdx;
    }
    return found;
}

void Eth_MainFunction(void)
{
    uint8 c;
    uint8 burst;
    Eth_TxRingEntryType *entry;
    uint8 txIdx;
    PduInfoType info;
    uint16 rxLength;
    boolean linkUp;

    if (Eth_Initialized == FALSE) {
        return;
    }

    for (c = 0U; c < ETH_NUM_CONTROLLER; ++c) {
        if (Eth_ControllerMode[c] != ETH_MODE_ACTIVE) {
            continue;
        }
        linkUp = (Eth_Hal_GetLinkState(c) == TRUE) ? TRUE : FALSE;

        if (linkUp == TRUE) {
            burst = 0U;
            while ((Eth_TxCount[c] > 0U) && (burst < ETH_TX_BURST)) {
                if (Eth_SelectTxIndex(c, &txIdx) == FALSE) {
                    Eth_FlushTxRing(c);
                    break;
                }
                entry = &Eth_TxRing[c][txIdx];
                if (Eth_Hal_Transmit(c, entry->Data, entry->Length) != E_OK) {
                    break;
                }
                ++Eth_Statistics[c].TxFrames;
                Eth_Statistics[c].TxBytes += (uint32)entry->Length;
                if (entry->HasHandle == TRUE) {
                    EthIf_TxConfirmation(entry->Handle);
                    entry->HasHandle = FALSE;
                }
                entry->Used = FALSE;
                --Eth_TxCount[c];
                ++burst;
            }
        }

        rxLength = 0U;
        if (Eth_Hal_Receive(c, Eth_RxBuffer, &rxLength) == TRUE) {
            if ((rxLength > 0U) && (rxLength <= ETH_MAX_FRAME_LEN)) {
                info.SduDataPtr = Eth_RxBuffer;
                info.SduMetaDataPtr = NULL_PTR;
                info.SduLength = rxLength;
                ++Eth_Statistics[c].RxFrames;
                Eth_Statistics[c].RxBytes += (uint32)rxLength;
                EthIf_RxIndication((PduIdType)c, &info);
            } else {
                ++Eth_Statistics[c].RxDiscarded;
            }
        }
    }
}

static Std_ReturnType Eth_TransmitInternal(uint8 controller, uint8 priority,
                                           const uint8 *data, uint16 len,
                                           boolean hasHandle, PduIdType handle)
{
    Eth_TxRingEntryType *entry = NULL_PTR;
    uint8 i;
    uint16 j;

    if (Eth_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (controller >= ETH_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((len == 0U) || (len > ETH_MAX_FRAME_LEN)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (priority >= ETH_NUM_PRIORITIES) {
        priority = (uint8)(ETH_NUM_PRIORITIES - 1U);
    }
    if (Eth_ControllerMode[controller] != ETH_MODE_ACTIVE) {
        return E_NOT_OK;
    }
    if (Eth_TxCount[controller] >= ETH_TX_RING_SIZE) {
        ++Eth_Statistics[controller].TxDropped;
        return E_NOT_OK;
    }

    for (i = 0U; i < ETH_TX_RING_SIZE; ++i) {
        if (Eth_TxRing[controller][i].Used == FALSE) {
            entry = &Eth_TxRing[controller][i];
            break;
        }
    }
    if (entry == NULL_PTR) {
        ++Eth_Statistics[controller].TxDropped;
        return E_NOT_OK;
    }
    for (j = 0U; j < len; ++j) {
        entry->Data[j] = data[j];
    }
    entry->Length = len;
    entry->Priority = priority;
    entry->Order = Eth_TxNextOrder[controller];
    ++Eth_TxNextOrder[controller];
    entry->Handle = handle;
    entry->HasHandle = hasHandle;
    entry->Used = TRUE;
    ++Eth_TxCount[controller];
    return E_OK;
}

Std_ReturnType Eth_TransmitWithPriority(uint8 controller, uint8 priority,
                                        const uint8 *data, uint16 len)
{
    return Eth_TransmitInternal(controller, priority, data, len, FALSE, 0U);
}

Std_ReturnType Eth_TransmitWithHandle(uint8 controller, uint8 priority,
                                      PduIdType txHandle, const uint8 *data,
                                      uint16 len)
{
    return Eth_TransmitInternal(controller, priority, data, len, TRUE,
                                txHandle);
}

Std_ReturnType Eth_Transmit(uint8 controller, const uint8 *data, uint16 len)
{
    return Eth_TransmitWithPriority(controller, 0U, data, len);
}

Std_ReturnType Eth_SetControllerMode(uint8 controller, uint8 mode)
{
    if (Eth_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_SET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (controller >= ETH_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (mode > ETH_MODE_ACTIVE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }
    if (Eth_Hal_SetControllerMode(controller, mode) != E_OK) {
        return E_NOT_OK;
    }

    if ((mode == ETH_MODE_DOWN) &&
        (Eth_ControllerMode[controller] != ETH_MODE_DOWN)) {
        Eth_Statistics[controller].TxDropped += (uint32)Eth_TxCount[controller];
        Eth_FlushTxRing(controller);
    }
    Eth_ControllerMode[controller] = (Eth_ModeType)mode;
    return E_OK;
}

Std_ReturnType Eth_GetControllerMode(uint8 controller, uint8 *mode)
{
    if (controller >= ETH_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (mode == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *mode = Eth_ControllerMode[controller];
    return E_OK;
}

boolean Eth_GetLinkState(uint8 controller)
{
    if ((Eth_Initialized == FALSE) || (controller >= ETH_NUM_CONTROLLER)) {
        return FALSE;
    }
    if (Eth_ControllerMode[controller] != ETH_MODE_ACTIVE) {
        return FALSE;
    }
    return (Eth_Hal_GetLinkState(controller) == TRUE) ? TRUE : FALSE;
}

void Eth_GetMacAddr(uint8 controller, uint8 *mac)
{
    uint8 i;

    if (mac == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return;
    }
    if (controller >= ETH_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        for (i = 0U; i < 6U; ++i) {
            mac[i] = 0U;
        }
        return;
    }
    Eth_Hal_GetMacAddr(controller, mac);
}

Std_ReturnType Eth_GetStatistics(uint8 controller, Eth_StatisticsType *stats)
{
    if (controller >= ETH_NUM_CONTROLLER) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = Eth_Statistics[controller];
    return E_OK;
}

void Eth_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_ETH;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
