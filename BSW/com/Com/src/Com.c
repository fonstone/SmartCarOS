/**
 * @file    Com.c
 * @brief   Com 实现：位打包信号 + 周期/事件 I-PDU 发送。
 */

#include "Com.h"
#include "PduR.h"
#include "Det.h"

#define COM_NUM_IPDUS       ((Com_IPduIdType)8U)
#define COM_NUM_SIGNALS     ((Com_SignalIdType)16U)
#define COM_MAX_IPDU_LEN    ((uint16)8U)
#define COM_NUM_GROUPS      ((uint16)4U)

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const Com_IPduConfigType Com_IPduConfig[COM_NUM_IPDUS] = {
    { 8U, 10U, COM_IPDU_MODE_PERIODIC, 0U },
    { 8U,  0U, COM_IPDU_MODE_EVENT,    0U },
    { 8U, 20U, COM_IPDU_MODE_MIXED,    1U },
    { 8U,  0U, COM_IPDU_MODE_EVENT,    1U },
    { 8U, 50U, COM_IPDU_MODE_PERIODIC, 2U },
    { 8U,  0U, COM_IPDU_MODE_EVENT,    2U },
    { 8U, 100U, COM_IPDU_MODE_PERIODIC, 3U },
    { 8U,  0U, COM_IPDU_MODE_EVENT,    3U }
};

static const Com_SignalConfigType Com_SignalConfig[COM_NUM_SIGNALS] = {
    { 0U,  0U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 0U, 16U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 0U, 32U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 0U, 48U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 1U,  0U,  8U, COM_SIGNAL_TYPE_UINT8,  TRUE },
    { 1U,  8U,  8U, COM_SIGNAL_TYPE_UINT8,  TRUE },
    { 1U, 16U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 1U, 32U, 32U, COM_SIGNAL_TYPE_UINT32, TRUE },
    { 2U,  0U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 2U, 16U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 2U, 32U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 2U, 48U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 3U,  0U,  8U, COM_SIGNAL_TYPE_UINT8,  TRUE },
    { 3U,  8U,  8U, COM_SIGNAL_TYPE_UINT8,  TRUE },
    { 3U, 16U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE },
    { 3U, 32U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 Com_TxBuffer[COM_NUM_IPDUS][COM_MAX_IPDU_LEN];
static uint8 Com_RxBuffer[COM_NUM_IPDUS][COM_MAX_IPDU_LEN];
static uint16 Com_TxCycleCounter[COM_NUM_IPDUS];
static boolean Com_IPduActive[COM_NUM_IPDUS];
static boolean Com_TxPending[COM_NUM_IPDUS];
static Com_StatusType Com_Status;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/**
 * @brief  按小端位序写入位域。
 */
static void Com_WriteBits(uint8 *buffer, uint8 startBit, uint8 bitSize, uint32 value)
{
    uint8 i;

    for (i = 0U; i < bitSize; ++i) {
        uint16 bit = (uint16)startBit + (uint16)i;
        uint8 mask = (uint8)(1U << (bit & 7U));
        if ((value & (1UL << i)) != 0UL) {
            buffer[bit >> 3U] |= mask;
        } else {
            buffer[bit >> 3U] &= (uint8)~mask;
        }
    }
}

/**
 * @brief  按小端位序读取位域。
 */
static uint32 Com_ReadBits(const uint8 *buffer, uint8 startBit, uint8 bitSize)
{
    uint32 value = 0UL;
    uint8 i;

    for (i = 0U; i < bitSize; ++i) {
        uint16 bit = (uint16)startBit + (uint16)i;
        if ((buffer[bit >> 3U] & (uint8)(1U << (bit & 7U))) != 0U) {
            value |= (1UL << i);
        }
    }
    return value;
}

/**
 * @brief  把任意宽度信号值转为 uint32。
 */
static uint32 Com_ValueFromPointer(const void *data, Com_SignalTypeType type)
{
    switch (type) {
    case COM_SIGNAL_TYPE_BOOLEAN:
    case COM_SIGNAL_TYPE_UINT8:
        return (uint32)(*(const uint8 *)data);
    case COM_SIGNAL_TYPE_SINT8:
        return (uint32)(uint8)(*(const sint8 *)data);
    case COM_SIGNAL_TYPE_UINT16:
        return (uint32)(*(const uint16 *)data);
    case COM_SIGNAL_TYPE_SINT16:
        return (uint32)(uint16)(*(const sint16 *)data);
    case COM_SIGNAL_TYPE_UINT32:
        return *(const uint32 *)data;
    case COM_SIGNAL_TYPE_SINT32:
        return (uint32)(*(const sint32 *)data);
    default:
        return 0UL;
    }
}

/**
 * @brief  把 uint32 写回任意宽度信号。
 */
static void Com_ValueToPointer(void *data, Com_SignalTypeType type, uint32 value)
{
    switch (type) {
    case COM_SIGNAL_TYPE_BOOLEAN:
    case COM_SIGNAL_TYPE_UINT8:
        *(uint8 *)data = (uint8)value;
        break;
    case COM_SIGNAL_TYPE_SINT8:
        *(sint8 *)data = (sint8)value;
        break;
    case COM_SIGNAL_TYPE_UINT16:
        *(uint16 *)data = (uint16)value;
        break;
    case COM_SIGNAL_TYPE_SINT16:
        *(sint16 *)data = (sint16)value;
        break;
    case COM_SIGNAL_TYPE_UINT32:
        *(uint32 *)data = value;
        break;
    case COM_SIGNAL_TYPE_SINT32:
        *(sint32 *)data = (sint32)value;
        break;
    default:
        break;
    }
}

void Com_Init(void)
{
    Com_IPduIdType ipdu;
    uint16 i;

    for (ipdu = 0U; ipdu < COM_NUM_IPDUS; ++ipdu) {
        for (i = 0U; i < COM_MAX_IPDU_LEN; ++i) {
            Com_TxBuffer[ipdu][i] = 0U;
            Com_RxBuffer[ipdu][i] = 0U;
        }
        Com_TxCycleCounter[ipdu] = 0U;
        Com_IPduActive[ipdu] = TRUE;
        Com_TxPending[ipdu] = FALSE;
    }
    Com_Status = COM_INIT;
}

void Com_DeInit(void)
{
    Com_Status = COM_UNINIT;
}

Std_ReturnType Com_SendSignal(Com_SignalIdType signalId, const void *signalData)
{
    const Com_SignalConfigType *cfg;

    if (Com_Status != COM_INIT) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((signalId >= COM_NUM_SIGNALS) || (signalData == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    cfg = &Com_SignalConfig[signalId];
    Com_WriteBits(Com_TxBuffer[cfg->ipduId], cfg->startBit, cfg->bitSize,
                  Com_ValueFromPointer(signalData, cfg->type));

    /* 事件型 I-PDU 立即触发发送。 */
    if ((Com_IPduConfig[cfg->ipduId].mode == COM_IPDU_MODE_EVENT) ||
        (Com_IPduConfig[cfg->ipduId].mode == COM_IPDU_MODE_MIXED)) {
        Com_TxPending[cfg->ipduId] = TRUE;
        (void)Com_TriggerIPDUSend(cfg->ipduId);
    }

    return E_OK;
}

Std_ReturnType Com_ReceiveSignal(Com_SignalIdType signalId, void *signalData)
{
    const Com_SignalConfigType *cfg;
    uint32 value;

    if (Com_Status != COM_INIT) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((signalId >= COM_NUM_SIGNALS) || (signalData == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    cfg = &Com_SignalConfig[signalId];
    value = Com_ReadBits(Com_RxBuffer[cfg->ipduId], cfg->startBit, cfg->bitSize);
    Com_ValueToPointer(signalData, cfg->type, value);
    return E_OK;
}

Std_ReturnType Com_InvalidateSignal(Com_SignalIdType signalId)
{
    const Com_SignalConfigType *cfg;

    if ((signalId >= COM_NUM_SIGNALS) || (Com_Status != COM_INIT)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    cfg = &Com_SignalConfig[signalId];
    Com_WriteBits(Com_TxBuffer[cfg->ipduId], cfg->startBit, cfg->bitSize, 0UL);
    if (cfg->updateBit == TRUE) {
        Com_TxPending[cfg->ipduId] = TRUE;
    }
    return E_OK;
}

Std_ReturnType Com_UpdateShadowSignal(Com_SignalIdType signalId,
                                      const void *signalData)
{
    const Com_SignalConfigType *cfg;

    if ((signalId >= COM_NUM_SIGNALS) || (signalData == NULL_PTR) ||
        (Com_Status != COM_INIT)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    cfg = &Com_SignalConfig[signalId];
    Com_WriteBits(Com_TxBuffer[cfg->ipduId], cfg->startBit, cfg->bitSize,
                  Com_ValueFromPointer(signalData, cfg->type));
    return E_OK;
}

Std_ReturnType Com_TriggerIPDUSend(Com_IPduIdType ipduId)
{
    PduInfoType info;

    if ((ipduId >= COM_NUM_IPDUS) || (Com_Status != COM_INIT)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (Com_IPduActive[ipduId] == FALSE) {
        return E_NOT_OK;
    }

    info.SduDataPtr = Com_TxBuffer[ipduId];
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = COM_MAX_IPDU_LEN;

    Com_TxPending[ipduId] = FALSE;
    return PduR_ComTransmit((PduIdType)ipduId, &info);
}

Std_ReturnType Com_TriggerIPDUSendWithMetaData(Com_IPduIdType ipduId,
                                               const uint8 *metaData,
                                               uint8 metaDataLength)
{
    PduInfoType info;

    if ((metaData == NULL_PTR) || (metaDataLength == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Com_TriggerIPDUSend(ipduId) != E_OK) {
        return E_NOT_OK;
    }

    (void)info;
    return E_OK;
}

Std_ReturnType Com_IPduGroupControl(uint16 groupId, boolean active)
{
    Com_IPduIdType ipdu;

    if (groupId >= COM_NUM_GROUPS) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    for (ipdu = 0U; ipdu < COM_NUM_IPDUS; ++ipdu) {
        if (Com_IPduConfig[ipdu].group == groupId) {
            Com_IPduActive[ipdu] = active;
        }
    }
    return E_OK;
}

void Com_MainFunctionTx(void)
{
    Com_IPduIdType ipdu;

    if (Com_Status != COM_INIT) {
        return;
    }

    for (ipdu = 0U; ipdu < COM_NUM_IPDUS; ++ipdu) {
        const Com_IPduConfigType *cfg = &Com_IPduConfig[ipdu];

        if ((cfg->mode != COM_IPDU_MODE_PERIODIC) &&
            (cfg->mode != COM_IPDU_MODE_MIXED)) {
            continue;
        }
        if (Com_IPduActive[ipdu] == FALSE) {
            continue;
        }

        ++Com_TxCycleCounter[ipdu];
        if (Com_TxCycleCounter[ipdu] >= (cfg->cycleMs / BSW_CFG_MAIN_FUNCTION_PERIOD_MS)) {
            Com_TxCycleCounter[ipdu] = 0U;
            if (Com_TxPending[ipdu] == FALSE) {
                (void)Com_TriggerIPDUSend(ipdu);
            }
        }
    }
}

void Com_MainFunctionRx(void)
{
    /* 接收由 Com_RxIndication 中断/回调驱动，主函数保留用于超时监控。 */
}

void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    Com_IPduIdType ipdu;
    uint16 i;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        return;
    }

    /* 接收 PDU 4/5 映射到 I-PDU 0/1。 */
    ipdu = (RxPduId < 4U) ? (Com_IPduIdType)RxPduId
                          : (Com_IPduIdType)(RxPduId - 4U);
    if (ipdu >= COM_NUM_IPDUS) {
        return;
    }

    for (i = 0U; (i < PduInfoPtr->SduLength) && (i < COM_MAX_IPDU_LEN); ++i) {
        Com_RxBuffer[ipdu][i] = PduInfoPtr->SduDataPtr[i];
    }
}

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (TxPduId < COM_NUM_IPDUS) {
        Com_TxPending[TxPduId] = FALSE;
        if (result != E_OK) {
            BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TX_CONFIRMATION, BSW_E_INTERNAL);
        }
    }
}

Com_StatusType Com_GetStatus(void)
{
    return Com_Status;
}

void Com_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_COM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
