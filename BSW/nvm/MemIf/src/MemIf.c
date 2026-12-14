/**
 * @file    MemIf.c
 * @brief   MemIf 实现：按设备 ID 路由到 Fee/Ea。
 */

#include "MemIf.h"
#include "Fee.h"
#include "Ea.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/** @brief 当前访问模式。 */
static uint8 MemIf_Mode;
/** @brief 是否已初始化。 */
static boolean MemIf_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  检查设备 ID 是否合法。
 */
static boolean MemIf_IsDeviceValid(uint8 DeviceId)
{
    return ((DeviceId == MEMIF_DEVICE_FEE) || (DeviceId == MEMIF_DEVICE_EA))
               ? TRUE
               : FALSE;
}

void MemIf_Init(void)
{
    Fee_Init();
    Ea_Init();
    MemIf_Mode = MEMIF_MODE_SLOW;
    MemIf_Initialized = TRUE;
}

Std_ReturnType MemIf_Read(uint8 DeviceId, uint16 BlockNumber,
                          uint16 BlockOffset, uint8 *DataBufferPtr,
                          uint16 Length)
{
    if (MemIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (DataBufferPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    switch (DeviceId) {
    case MEMIF_DEVICE_FEE:
        return Fee_Read(BlockNumber, BlockOffset, DataBufferPtr, Length);
    case MEMIF_DEVICE_EA:
        return Ea_Read(BlockNumber, BlockOffset, DataBufferPtr, Length);
    default:
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
}

Std_ReturnType MemIf_Write(uint8 DeviceId, uint16 BlockNumber,
                           const uint8 *DataBufferPtr)
{
    if (MemIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (DataBufferPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    switch (DeviceId) {
    case MEMIF_DEVICE_FEE:
        return Fee_Write(BlockNumber, DataBufferPtr);
    case MEMIF_DEVICE_EA:
        return Ea_Write(BlockNumber, DataBufferPtr);
    default:
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
}

Std_ReturnType MemIf_Erase(uint8 DeviceId, uint16 BlockNumber)
{
    if (MemIf_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    switch (DeviceId) {
    case MEMIF_DEVICE_FEE:
        return Fee_Erase(BlockNumber);
    case MEMIF_DEVICE_EA:
        return Ea_Erase(BlockNumber);
    default:
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
}

uint8 MemIf_GetStatus(uint8 DeviceId)
{
    switch (DeviceId) {
    case MEMIF_DEVICE_FEE:
        return Fee_GetStatus();
    case MEMIF_DEVICE_EA:
        return Ea_GetStatus();
    default:
        return MEMIF_UNINIT;
    }
}

uint8 MemIf_GetJobResult(uint8 DeviceId)
{
    switch (DeviceId) {
    case MEMIF_DEVICE_FEE:
        return Fee_GetJobResult();
    case MEMIF_DEVICE_EA:
        return Ea_GetJobResult();
    default:
        return MEMIF_JOB_FAILED;
    }
}

void MemIf_SetMode(uint8 Mode)
{
    if ((Mode != MEMIF_MODE_SLOW) && (Mode != MEMIF_MODE_FAST)) {
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_SET_MODE,
                       BSW_E_PARAM_MODE);
        return;
    }
    MemIf_Mode = Mode;
    if (Mode == MEMIF_MODE_FAST) {
        /* 快速模式优先推进挂起作业，缩短掉电前的写入窗口。 */
        MemIf_MainFunction();
    }
}

uint8 MemIf_GetMode(void)
{
    return MemIf_Mode;
}

Std_ReturnType MemIf_InvalidateBlock(uint8 DeviceId, uint16 BlockNumber)
{
    if (MemIf_IsDeviceValid(DeviceId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    return MemIf_Erase(DeviceId, BlockNumber);
}

void MemIf_MainFunction(void)
{
    Fee_MainFunction();
    Ea_MainFunction();
}

void MemIf_GetVersionInfo(Std_VersionInfoType *VersionInfo)
{
    if (VersionInfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_MEMIF, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    VersionInfo->vendorID = SMARTCAROS_VENDOR_ID;
    VersionInfo->moduleID = BSW_MODULE_ID_MEMIF;
    VersionInfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    VersionInfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    VersionInfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
