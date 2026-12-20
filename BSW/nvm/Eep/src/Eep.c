/**
 * @file    Eep.c
 * @brief   Eep 实现：2048 字节 EEPROM 模拟与同步读写擦。
 */

#include "Eep.h"
#include "Det.h"

#include <string.h>

#if defined(__GNUC__)
#define EEP_WEAK                __attribute__((weak))
#else
#define EEP_WEAK
#endif

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/** @brief 模拟 EEPROM 内容。 */
static uint8 Eep_Memory[EEP_TOTAL_SIZE];
/** @brief 驱动状态。 */
static uint8 Eep_Status;
/** @brief 最近作业结果。 */
static uint8 Eep_JobResult;
/** @brief 首次初始化是否已完成上电态建模。 */
static boolean Eep_PowerOnDone;
/** @brief 驱动统计。 */
static Eep_StatisticsType Eep_Statistics;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  判断地址范围是否落在模拟 EEPROM 内。
 */
static boolean Eep_IsRangeValid(uint32 Address, uint32 Length)
{
    if (Address >= EEP_TOTAL_SIZE) {
        return FALSE;
    }
    if (Length > (EEP_TOTAL_SIZE - Address)) {
        return FALSE;
    }
    return TRUE;
}

/**
 * @brief  检查驱动是否已初始化。
 */
static boolean Eep_IsReady(uint8 ApiId)
{
    if (Eep_Status == EEP_UNINIT) {
        BSW_DET_REPORT(BSW_MODULE_ID_EEP, ApiId, BSW_E_PARAM_UNINIT);
        return FALSE;
    }
    return TRUE;
}

EEP_WEAK Std_ReturnType Eep_Hal_Read(uint32 Address, uint8 *Data, uint32 Length)
{
    if (Data == NULL_PTR) {
        return E_NOT_OK;
    }
    if (!Eep_IsRangeValid(Address, Length)) {
        return E_NOT_OK;
    }
    (void)memcpy(Data, &Eep_Memory[Address], (size_t)Length);
    return E_OK;
}

EEP_WEAK Std_ReturnType Eep_Hal_Write(uint32 Address, const uint8 *Data,
                                      uint32 Length)
{
    if (Data == NULL_PTR) {
        return E_NOT_OK;
    }
    if (!Eep_IsRangeValid(Address, Length)) {
        return E_NOT_OK;
    }
    (void)memcpy(&Eep_Memory[Address], Data, (size_t)Length);
    return E_OK;
}

EEP_WEAK Std_ReturnType Eep_Hal_GetInfo(Eep_HalInfoType *Info)
{
    if (Info == NULL_PTR) {
        return E_NOT_OK;
    }
    Info->TotalSize = EEP_TOTAL_SIZE;
    Info->EccSupported = 0U;
    Info->WriteProtected = 0U;
    Info->EccErrorCount = 0U;
    Info->WriteCycleCount = 0UL;
    return E_OK;
}

EEP_WEAK Std_ReturnType Eep_Hal_Erase(uint32 Address, uint32 Length)
{
    if (!Eep_IsRangeValid(Address, Length)) {
        return E_NOT_OK;
    }
    (void)memset(&Eep_Memory[Address], 0xFF, (size_t)Length);
    return E_OK;
}

void Eep_Init(void)
{
    if (Eep_PowerOnDone == FALSE) {
        /* 模拟器件上电后的擦除态。 */
        (void)memset(Eep_Memory, 0xFF, (size_t)EEP_TOTAL_SIZE);
        Eep_Statistics.Reads = 0UL;
        Eep_Statistics.Writes = 0UL;
        Eep_Statistics.Erases = 0UL;
        Eep_Statistics.FailedOps = 0UL;
        Eep_Statistics.WriteProtectedRejects = 0UL;
        Eep_Statistics.EccErrors = 0UL;
        Eep_PowerOnDone = TRUE;
    }
    Eep_Status = EEP_IDLE;
    Eep_JobResult = EEP_JOB_OK;
}

void Eep_DeInit(void)
{
    Eep_Status = EEP_UNINIT;
    Eep_JobResult = EEP_JOB_FAILED;
}

Std_ReturnType Eep_Read(uint32 Address, uint8 *Data, uint32 Length)
{
    if (!Eep_IsReady(BSW_API_RECEIVE)) {
        return E_NOT_OK;
    }
    if (Data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_EEP, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Length == 0U) {
        Eep_JobResult = EEP_JOB_OK;
        return E_OK;
    }
    if (!Eep_IsRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_EEP, BSW_API_RECEIVE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    Eep_JobResult = EEP_JOB_PENDING;
    if (Eep_Hal_Read(Address, Data, Length) != E_OK) {
        ++Eep_Statistics.FailedOps;
        Eep_JobResult = EEP_JOB_FAILED;
        return E_NOT_OK;
    }
    ++Eep_Statistics.Reads;
    Eep_JobResult = EEP_JOB_OK;
    return E_OK;
}

Std_ReturnType Eep_Write(uint32 Address, const uint8 *Data, uint32 Length)
{
    if (!Eep_IsReady(BSW_API_TRANSMIT)) {
        return E_NOT_OK;
    }
    if (Data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_EEP, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Length == 0U) {
        Eep_JobResult = EEP_JOB_OK;
        return E_OK;
    }
    if (!Eep_IsRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_EEP, BSW_API_TRANSMIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    Eep_JobResult = EEP_JOB_PENDING;
    if (Eep_Hal_Write(Address, Data, Length) != E_OK) {
        ++Eep_Statistics.FailedOps;
        Eep_JobResult = EEP_JOB_FAILED;
        return E_NOT_OK;
    }
    ++Eep_Statistics.Writes;
    Eep_JobResult = EEP_JOB_OK;
    return E_OK;
}

Std_ReturnType Eep_Erase(uint32 Address, uint32 Length)
{
    if (!Eep_IsReady(BSW_API_SET_MODE)) {
        return E_NOT_OK;
    }
    if (Length == 0U) {
        Eep_JobResult = EEP_JOB_OK;
        return E_OK;
    }
    if (!Eep_IsRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_EEP, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    Eep_JobResult = EEP_JOB_PENDING;
    if (Eep_Hal_Erase(Address, Length) != E_OK) {
        ++Eep_Statistics.FailedOps;
        Eep_JobResult = EEP_JOB_FAILED;
        return E_NOT_OK;
    }
    ++Eep_Statistics.Erases;
    Eep_JobResult = EEP_JOB_OK;
    return E_OK;
}

Std_ReturnType Eep_GetStatistics(Eep_StatisticsType *Stats)
{
    if (Stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_EEP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *Stats = Eep_Statistics;
    return E_OK;
}

void Eep_ResetStatistics(void)
{
    Eep_Statistics.Reads = 0UL;
    Eep_Statistics.Writes = 0UL;
    Eep_Statistics.Erases = 0UL;
    Eep_Statistics.FailedOps = 0UL;
    Eep_Statistics.WriteProtectedRejects = 0UL;
    Eep_Statistics.EccErrors = 0UL;
}

uint8 Eep_GetStatus(void)
{
    return Eep_Status;
}

uint8 Eep_GetJobResult(void)
{
    if (Eep_Status == EEP_UNINIT) {
        return EEP_JOB_FAILED;
    }
    return Eep_JobResult;
}

void Eep_GetVersionInfo(Std_VersionInfoType *VersionInfo)
{
    if (VersionInfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_EEP, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    VersionInfo->vendorID = SMARTCAROS_VENDOR_ID;
    VersionInfo->moduleID = BSW_MODULE_ID_EEP;
    VersionInfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    VersionInfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    VersionInfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
