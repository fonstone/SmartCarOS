/**
 * @file    Com.c
 * @brief   Com 实现：大小端信号打包 + 更新位 + 周期/事件发送 + 组控制。
 */

#include "Com.h"
#include "PduR.h"
#include "Det.h"

#define COM_NUM_IPDUS       ((Com_IPduIdType)8U)
#define COM_NUM_SIGNALS     ((Com_SignalIdType)16U)
#define COM_MAX_IPDU_LEN    ((uint16)64U)
#define COM_NUM_GROUPS      ((uint16)4U)
#define COM_MAX_METADATA    ((uint8)32U)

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
    { 0U,  0U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 0U, 16U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 0U, 32U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 0U, 48U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 1U,  0U,  8U, COM_SIGNAL_TYPE_UINT8,  TRUE, FALSE },
    { 1U,  8U,  8U, COM_SIGNAL_TYPE_UINT8,  TRUE, FALSE },
    { 1U, 16U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 1U, 32U, 32U, COM_SIGNAL_TYPE_UINT32, TRUE, FALSE },
    { 2U,  0U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 2U, 16U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 2U, 32U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 2U, 48U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 3U,  0U,  8U, COM_SIGNAL_TYPE_UINT8,  TRUE, FALSE },
    { 3U,  8U,  8U, COM_SIGNAL_TYPE_UINT8,  TRUE, FALSE },
    { 3U, 16U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE },
    { 3U, 32U, 16U, COM_SIGNAL_TYPE_UINT16, TRUE, FALSE }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 Com_TxBuffer[COM_NUM_IPDUS][COM_MAX_IPDU_LEN];
static uint8 Com_RxBuffer[COM_NUM_IPDUS][COM_MAX_IPDU_LEN];
static uint8 Com_TxMetaData[COM_NUM_IPDUS][COM_MAX_METADATA];
static uint16 Com_TxCycleCounter[COM_NUM_IPDUS];
static boolean Com_IPduActive[COM_NUM_IPDUS];
static boolean Com_TxPending[COM_NUM_IPDUS];
static boolean Com_SignalUpdate[COM_NUM_SIGNALS];
static Com_RxCallbackType Com_RxCallbacks[COM_NUM_SIGNALS];
static Com_StatusType Com_Status;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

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

/**
 * @brief  按配置把信号写入 I-PDU 缓冲。
 */
static void Com_WriteSignalToBuffer(uint8 *buffer, const Com_SignalConfigType *cfg,
                                    uint32 value)
{
    Com_PackSignal(buffer, cfg->startBit, cfg->bitSize, value, cfg->isBigEndian);
}

void Com_PackSignal(uint8 *pduBuf, uint16 bitPos, uint8 bitLen, uint32 value,
                    boolean isBigEndian)
{
    uint16 byteIdx;
    uint8 bitIdx;
    uint8 remaining;
    uint8 chunk;
    uint16 mask;

    if ((pduBuf == NULL_PTR) || (bitLen == 0U) || (bitLen > 32U)) {
        return;
    }
    byteIdx = (uint16)(bitPos / 8U);
    bitIdx = (uint8)(bitPos % 8U);
    remaining = bitLen;

    while (remaining > 0U) {
        chunk = (uint8)(((uint8)(8U - bitIdx) < remaining)
                            ? (uint8)(8U - bitIdx)
                            : remaining);
        mask = (uint16)((1UL << chunk) - 1UL);

        if (isBigEndian == TRUE) {
            uint8 shift = (uint8)(8U - bitIdx - chunk);

            pduBuf[byteIdx] &= (uint8)~(uint8)(mask << shift);
            pduBuf[byteIdx] |= (uint8)(((value >> (remaining - chunk)) & mask)
                                       << shift);
        } else {
            pduBuf[byteIdx] &= (uint8)~(uint8)(mask << bitIdx);
            pduBuf[byteIdx] |= (uint8)((value & mask) << bitIdx);
            value >>= chunk;
        }
        remaining = (uint8)(remaining - chunk);
        ++byteIdx;
        bitIdx = 0U;
    }
}

uint32 Com_UnpackSignal(const uint8 *pduBuf, uint16 bitPos, uint8 bitLen,
                        boolean isBigEndian)
{
    uint16 byteIdx;
    uint8 bitIdx;
    uint8 remaining;
    uint8 chunk;
    uint16 mask;
    uint32 value = 0UL;
    uint8 shift = 0U;

    if ((pduBuf == NULL_PTR) || (bitLen == 0U) || (bitLen > 32U)) {
        return 0UL;
    }
    byteIdx = (uint16)(bitPos / 8U);
    bitIdx = (uint8)(bitPos % 8U);
    remaining = bitLen;

    while (remaining > 0U) {
        uint32 bits;

        chunk = (uint8)(((uint8)(8U - bitIdx) < remaining)
                            ? (uint8)(8U - bitIdx)
                            : remaining);
        mask = (uint16)((1UL << chunk) - 1UL);

        if (isBigEndian == TRUE) {
            bits = (uint32)((pduBuf[byteIdx] >> (8U - bitIdx - chunk)) &
                            (uint8)mask);
            value = (value << chunk) | bits;
        } else {
            bits = (uint32)((pduBuf[byteIdx] >> bitIdx) & (uint8)mask);
            value |= (bits << shift);
            shift = (uint8)(shift + chunk);
        }
        remaining = (uint8)(remaining - chunk);
        ++byteIdx;
        bitIdx = 0U;
    }
    return value;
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
        for (i = 0U; i < COM_MAX_METADATA; ++i) {
            Com_TxMetaData[ipdu][i] = 0U;
        }
        Com_TxCycleCounter[ipdu] = 0U;
        Com_IPduActive[ipdu] = TRUE;
        Com_TxPending[ipdu] = FALSE;
    }
    for (i = 0U; i < COM_NUM_SIGNALS; ++i) {
        Com_SignalUpdate[i] = FALSE;
        Com_RxCallbacks[i] = NULL_PTR;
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
    const Com_IPduConfigType *ipduCfg;

    if (Com_Status != COM_INIT) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((signalId >= COM_NUM_SIGNALS) || (signalData == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    cfg = &Com_SignalConfig[signalId];
    Com_WriteSignalToBuffer(Com_TxBuffer[cfg->ipduId], cfg,
                            Com_ValueFromPointer(signalData, cfg->type));
    Com_SignalUpdate[signalId] = TRUE;

    ipduCfg = &Com_IPduConfig[cfg->ipduId];
    if (((ipduCfg->mode == COM_IPDU_MODE_EVENT) ||
         (ipduCfg->mode == COM_IPDU_MODE_MIXED)) &&
        (Com_IPduActive[cfg->ipduId] == TRUE)) {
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
    if (Com_IPduActive[cfg->ipduId] == FALSE) {
        return E_NOT_OK;
    }
    value = Com_UnpackSignal(Com_RxBuffer[cfg->ipduId], cfg->startBit,
                             cfg->bitSize, cfg->isBigEndian);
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
    Com_WriteSignalToBuffer(Com_TxBuffer[cfg->ipduId], cfg, 0UL);
    Com_SignalUpdate[signalId] = TRUE;
    if (cfg->updateBit == TRUE) {
        Com_TxPending[cfg->ipduId] = TRUE;
        if ((Com_IPduConfig[cfg->ipduId].mode == COM_IPDU_MODE_EVENT) ||
            (Com_IPduConfig[cfg->ipduId].mode == COM_IPDU_MODE_MIXED)) {
            if (Com_IPduActive[cfg->ipduId] == TRUE) {
                (void)Com_TriggerIPDUSend(cfg->ipduId);
            }
        }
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
    Com_WriteSignalToBuffer(Com_TxBuffer[cfg->ipduId], cfg,
                            Com_ValueFromPointer(signalData, cfg->type));
    return E_OK;
}

/**
 * @brief  执行 I-PDU 发送，可附带元数据。
 */
static Std_ReturnType Com_TransmitIpdu(Com_IPduIdType ipduId,
                                       const uint8 *metaData)
{
    PduInfoType info;
    Std_ReturnType ret;

    info.SduDataPtr = Com_TxBuffer[ipduId];
    info.SduMetaDataPtr = (metaData == NULL_PTR) ? NULL_PTR
                                                 : Com_TxMetaData[ipduId];
    info.SduLength = Com_IPduConfig[ipduId].length;
    if (info.SduLength > COM_MAX_IPDU_LEN) {
        info.SduLength = COM_MAX_IPDU_LEN;
    }

    ret = PduR_ComTransmit((PduIdType)ipduId, &info);
    if (ret == E_OK) {
        Com_TxPending[ipduId] = FALSE;
    } else {
        Com_TxPending[ipduId] = TRUE;
    }
    return ret;
}

Std_ReturnType Com_TriggerIPDUSend(Com_IPduIdType ipduId)
{
    if ((ipduId >= COM_NUM_IPDUS) || (Com_Status != COM_INIT)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (Com_IPduActive[ipduId] == FALSE) {
        return E_NOT_OK;
    }
    return Com_TransmitIpdu(ipduId, NULL_PTR);
}

Std_ReturnType Com_TriggerIPDUSendWithMetaData(Com_IPduIdType ipduId,
                                               const uint8 *metaData,
                                               uint8 metaDataLength)
{
    uint8 i;

    if ((metaData == NULL_PTR) || (metaDataLength == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((metaDataLength > COM_MAX_METADATA) || (ipduId >= COM_NUM_IPDUS) ||
        (Com_Status != COM_INIT)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Com_IPduActive[ipduId] == FALSE) {
        return E_NOT_OK;
    }
    for (i = 0U; i < metaDataLength; ++i) {
        Com_TxMetaData[ipduId][i] = metaData[i];
    }
    return Com_TransmitIpdu(ipduId, metaData);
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
            if (active == FALSE) {
                Com_TxPending[ipdu] = FALSE;
                Com_TxCycleCounter[ipdu] = 0U;
            }
        }
    }
    return E_OK;
}

void Com_MainFunctionTx(void)
{
    Com_IPduIdType ipdu;
    uint16 period = (uint16)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;

    if (Com_Status != COM_INIT) {
        return;
    }
    if (period == 0U) {
        period = 1U;
    }

    for (ipdu = 0U; ipdu < COM_NUM_IPDUS; ++ipdu) {
        const Com_IPduConfigType *cfg = &Com_IPduConfig[ipdu];
        uint16 cycles;

        if ((cfg->mode != COM_IPDU_MODE_PERIODIC) &&
            (cfg->mode != COM_IPDU_MODE_MIXED)) {
            if ((cfg->mode == COM_IPDU_MODE_EVENT) &&
                (Com_IPduActive[ipdu] == TRUE) &&
                (Com_TxPending[ipdu] == TRUE)) {
                (void)Com_TriggerIPDUSend(ipdu);
            }
            continue;
        }
        if ((Com_IPduActive[ipdu] == FALSE) || (cfg->cycleMs == 0U)) {
            continue;
        }
        cycles = (uint16)((cfg->cycleMs + period - 1U) / period);
        if (cycles == 0U) {
            cycles = 1U;
        }
        ++Com_TxCycleCounter[ipdu];
        if (Com_TxCycleCounter[ipdu] >= cycles) {
            Com_TxCycleCounter[ipdu] = 0U;
            if (Com_TxPending[ipdu] == FALSE) {
                (void)Com_TriggerIPDUSend(ipdu);
            }
        }
    }
}

void Com_MainFunctionRx(void)
{
    /* 接收由 Com_RxIndication 回调驱动，主函数保留给超时监控扩展。 */
}

void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    Com_IPduIdType ipdu;
    uint16 i;
    uint16 limit;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        return;
    }
    if (Com_Status != COM_INIT) {
        return;
    }

    /* 兼容既有映射：0..3 直接映射，4..7 映射到 0..3（直接调用场景）。 */
    ipdu = (RxPduId < 4U) ? (Com_IPduIdType)RxPduId
                          : (Com_IPduIdType)(RxPduId - 4U);
    if (ipdu >= COM_NUM_IPDUS) {
        return;
    }
    if (Com_IPduActive[ipdu] == FALSE) {
        return;
    }

    limit = Com_IPduConfig[ipdu].length;
    if (limit > COM_MAX_IPDU_LEN) {
        limit = COM_MAX_IPDU_LEN;
    }
    for (i = 0U; (i < PduInfoPtr->SduLength) && (i < limit); ++i) {
        Com_RxBuffer[ipdu][i] = PduInfoPtr->SduDataPtr[i];
    }

    for (i = 0U; i < COM_NUM_SIGNALS; ++i) {
        if (Com_SignalConfig[i].ipduId == ipdu) {
            if (Com_SignalConfig[i].updateBit == TRUE) {
                Com_SignalUpdate[i] = TRUE;
            }
            if (Com_RxCallbacks[i] != NULL_PTR) {
                Com_RxCallbacks[i]((Com_SignalIdType)i);
            }
        }
    }
}

void Com_TxConfirmation(PduIdType TxPduId, Std_ReturnType result)
{
    if (TxPduId < COM_NUM_IPDUS) {
        Com_TxPending[TxPduId] = FALSE;
        if (result != E_OK) {
            BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_TX_CONFIRMATION,
                           BSW_E_INTERNAL);
        }
    }
}

boolean Com_GetSignalUpdateFlag(Com_SignalIdType signalId)
{
    if ((signalId >= COM_NUM_SIGNALS) || (Com_Status != COM_INIT)) {
        return FALSE;
    }
    return Com_SignalUpdate[signalId];
}

void Com_ResetSignalUpdateFlag(Com_SignalIdType signalId)
{
    if ((signalId < COM_NUM_SIGNALS) && (Com_Status == COM_INIT)) {
        Com_SignalUpdate[signalId] = FALSE;
    }
}

Std_ReturnType Com_RegisterRxCallback(Com_SignalIdType signalId,
                                      Com_RxCallbackType callback)
{
    if ((signalId >= COM_NUM_SIGNALS) || (Com_Status != COM_INIT)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Com_RxCallbacks[signalId] = callback;
    return E_OK;
}

Com_StatusType Com_GetStatus(void)
{
    return Com_Status;
}

void Com_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_COM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_COM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
