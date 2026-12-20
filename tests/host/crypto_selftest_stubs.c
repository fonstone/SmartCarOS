/**
 * @file    crypto_selftest_stubs.c
 * @brief   密码栈主机自检的最小桩：Det、NvM、PduR、Com。
 *
 * 仅用于 tests/host/crypto_selftest.c 的独立构建，不参与 CMake 测试目标
 * （tests/CMakeLists.txt 只收集 test_*.c）。
 */

#include <string.h>

#include "Std_Types.h"
#include "Det.h"
#include "PduR.h"
#include "SecOC.h"

#include "crypto_selftest_stubs.h"

/*==============================================================================
 * Det
 *============================================================================*/

uint32 g_detCount;

Std_ReturnType Det_ReportError(uint16 ModuleId, uint8 InstanceId,
                               uint8 ApiId, uint8 ErrorId)
{
    (void)ModuleId;
    (void)InstanceId;
    (void)ApiId;
    (void)ErrorId;
    ++g_detCount;
    return E_OK;
}

Std_ReturnType Det_ReportRuntimeError(uint16 ModuleId, uint8 InstanceId,
                                      uint8 ApiId, uint8 ErrorId)
{
    return Det_ReportError(ModuleId, InstanceId, ApiId, ErrorId);
}

Std_ReturnType Det_ReportTransientFault(uint16 ModuleId, uint8 InstanceId,
                                        uint8 ApiId, uint8 ErrorId)
{
    return Det_ReportError(ModuleId, InstanceId, ApiId, ErrorId);
}

/*==============================================================================
 * NvM（模拟 Fvm 使用的块 2：4 字节，异步请求语义）
 *============================================================================*/

#define HOST_NVM_BLOCK_SIZE     ((uint16)4U)

static uint8 g_nvmBlock[HOST_NVM_BLOCK_SIZE];
static uint16 g_nvmLength;
static uint8 g_nvmResult = 0U;      /* 0 = NVM_REQ_OK */
uint32 g_nvmWriteCount;

Std_ReturnType NvM_ReadBlock(uint16 BlockId, void *NvM_DstPtr)
{
    if ((BlockId != 2U) || (NvM_DstPtr == NULL_PTR) ||
        (g_nvmLength != HOST_NVM_BLOCK_SIZE)) {
        return E_NOT_OK;
    }
    (void)memcpy(NvM_DstPtr, g_nvmBlock, HOST_NVM_BLOCK_SIZE);
    g_nvmResult = 0U;
    return E_OK;
}

Std_ReturnType NvM_WriteBlock(uint16 BlockId, const void *NvM_SrcPtr)
{
    if ((BlockId != 2U) || (NvM_SrcPtr == NULL_PTR)) {
        return E_NOT_OK;
    }
    (void)memcpy(g_nvmBlock, NvM_SrcPtr, HOST_NVM_BLOCK_SIZE);
    g_nvmLength = HOST_NVM_BLOCK_SIZE;
    g_nvmResult = 0U;
    ++g_nvmWriteCount;
    return E_OK;
}

Std_ReturnType NvM_GetErrorStatus(uint16 BlockId, uint8 *RequestResultPtr)
{
    if ((BlockId != 2U) || (RequestResultPtr == NULL_PTR)) {
        return E_NOT_OK;
    }
    *RequestResultPtr = g_nvmResult;
    return E_OK;
}

void HostStubs_ResetNvm(void)
{
    g_nvmLength = 0U;
    g_nvmResult = 0U;
}

/**
 * @brief  调度器/Dem/Dlt/FiM 桩（单模块自检用，不链接完整诊断栈）。
 */
void SchM_Enter_Exclusive(uint8 area)
{
    (void)area;
}

void SchM_Exit_Exclusive(uint8 area)
{
    (void)area;
}

boolean Dem_IsInitialized(void)
{
    return TRUE;
}

Std_ReturnType Dem_ReportErrorStatus(uint16 EventId, uint8 EventStatus)
{
    (void)EventId;
    (void)EventStatus;
    return E_OK;
}

boolean Dlt_IsInitialized(void)
{
    return FALSE;
}

Std_ReturnType Dlt_SendLogLevel(uint16 messageId, uint8 severity, uint32 value)
{
    (void)messageId;
    (void)severity;
    (void)value;
    return E_OK;
}

Std_ReturnType FiM_SetFunctionPermission(uint16 Fid, boolean Permission)
{
    (void)Fid;
    (void)Permission;
    return E_OK;
}

/*==============================================================================
 * PduR / Com 回环
 *============================================================================*/

uint8  g_lastSecOCFrame[64];
uint16 g_lastSecOCLength;
uint32 g_pduRTxCount;

Std_ReturnType PduR_SecOCTransmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    PduInfoType rxInfo;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduLength > sizeof(g_lastSecOCFrame)) {
        return E_NOT_OK;
    }

    (void)TxPduId;
    (void)memcpy(g_lastSecOCFrame, PduInfoPtr->SduDataPtr,
                 PduInfoPtr->SduLength);
    g_lastSecOCLength = PduInfoPtr->SduLength;
    ++g_pduRTxCount;

    /* 回环：模拟总线把安全帧送回 SecOC 接收路径。 */
    rxInfo.SduDataPtr = g_lastSecOCFrame;
    rxInfo.SduMetaDataPtr = NULL_PTR;
    rxInfo.SduLength = g_lastSecOCLength;
    SecOC_RxIndication(0U, &rxInfo);
    return E_OK;
}

uint8  g_comRxData[64];
uint16 g_comRxLength;
uint32 g_comRxCount;
PduIdType g_comRxPduId;

void Com_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        return;
    }
    g_comRxPduId = RxPduId;
    g_comRxLength = PduInfoPtr->SduLength;
    (void)memcpy(g_comRxData, PduInfoPtr->SduDataPtr, PduInfoPtr->SduLength);
    ++g_comRxCount;
}
