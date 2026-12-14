/**
 * @file    Eth.c
 * @brief   Eth 实现：发送环 + 控制器模式 + 接收轮询 + HAL 弱符号。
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
    uint8   Data[ETH_FRAME_SIZE];
    uint16  Length;
    boolean Used;
} Eth_TxRingEntryType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Eth_TxRingEntryType Eth_TxRing[ETH_NUM_CONTROLLER][ETH_TX_RING_SIZE];
static uint8 Eth_TxHead[ETH_NUM_CONTROLLER];
static uint8 Eth_TxTail[ETH_NUM_CONTROLLER];
static uint8 Eth_TxCount[ETH_NUM_CONTROLLER];
static Eth_ModeType Eth_ControllerMode[ETH_NUM_CONTROLLER];
static Eth_StatisticsType Eth_Statistics[ETH_NUM_CONTROLLER];
static uint8 Eth_RxBuffer[ETH_FRAME_SIZE];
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

/**
 * @brief  清空指定控制器的发送环。
 */
static void Eth_FlushTxRing(uint8 controller)
{
    uint8 i;

    for (i = 0U; i < ETH_TX_RING_SIZE; ++i) {
        Eth_TxRing[controller][i].Used = FALSE;
        Eth_TxRing[controller][i].Length = 0U;
    }
    Eth_TxHead[controller] = 0U;
    Eth_TxTail[controller] = 0U;
    Eth_TxCount[controller] = 0U;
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
    }
    Eth_Initialized = TRUE;
}

void Eth_DeInit(void)
{
    uint8 c;

    for (c = 0U; c < ETH_NUM_CONTROLLER; ++c) {
        Eth_FlushTxRing(c);
        Eth_ControllerMode[c] = ETH_MODE_DOWN;
    }
    Eth_Initialized = FALSE;
}

void Eth_MainFunction(void)
{
    uint8 c;
    uint8 burst;
    Eth_TxRingEntryType *entry;
    PduInfoType info;
    uint16 rxLength;

    if (Eth_Initialized == FALSE) {
        return;
    }

    for (c = 0U; c < ETH_NUM_CONTROLLER; ++c) {
        if (Eth_ControllerMode[c] != ETH_MODE_ACTIVE) {
            continue;
        }

        /* 排空发送环：HAL 返回 E_NOT_OK 时保留表项，下周期重试。 */
        burst = 0U;
        while ((Eth_TxCount[c] > 0U) && (burst < ETH_TX_BURST)) {
            entry = &Eth_TxRing[c][Eth_TxTail[c]];
            if (entry->Used == FALSE) {
                /* 防御：环状态不一致时强制复位。 */
                Eth_FlushTxRing(c);
                break;
            }
            if (Eth_Hal_Transmit(c, entry->Data, entry->Length) != E_OK) {
                break;
            }
            entry->Used = FALSE;
            Eth_TxTail[c] = (uint8)((Eth_TxTail[c] + 1U) % ETH_TX_RING_SIZE);
            --Eth_TxCount[c];
            ++Eth_Statistics[c].TxFrames;
            ++burst;
        }

        /* 轮询接收：每次主函数最多上送一帧，避免饿死其它控制器。 */
        rxLength = 0U;
        if (Eth_Hal_Receive(c, Eth_RxBuffer, &rxLength) == TRUE) {
            if ((rxLength > 0U) && (rxLength <= ETH_FRAME_SIZE)) {
                info.SduDataPtr = Eth_RxBuffer;
                info.SduMetaDataPtr = NULL_PTR;
                info.SduLength = rxLength;
                ++Eth_Statistics[c].RxFrames;
                EthIf_RxIndication((PduIdType)c, &info);
            } else {
                ++Eth_Statistics[c].RxDiscarded;
            }
        }
    }
}

Std_ReturnType Eth_Transmit(uint8 controller, const uint8 *data, uint16 len)
{
    Eth_TxRingEntryType *entry;
    uint16 i;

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
    if ((len == 0U) || (len > ETH_FRAME_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Eth_ControllerMode[controller] != ETH_MODE_ACTIVE) {
        return E_NOT_OK;
    }
    if (Eth_TxCount[controller] >= ETH_TX_RING_SIZE) {
        ++Eth_Statistics[controller].TxDropped;
        return E_NOT_OK;
    }

    entry = &Eth_TxRing[controller][Eth_TxHead[controller]];
    for (i = 0U; i < len; ++i) {
        entry->Data[i] = data[i];
    }
    entry->Length = len;
    entry->Used = TRUE;
    Eth_TxHead[controller] = (uint8)((Eth_TxHead[controller] + 1U) % ETH_TX_RING_SIZE);
    ++Eth_TxCount[controller];
    return E_OK;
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

    if ((mode == ETH_MODE_DOWN) && (Eth_ControllerMode[controller] != ETH_MODE_DOWN)) {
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
        BSW_DET_REPORT(BSW_MODULE_ID_ETH, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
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
