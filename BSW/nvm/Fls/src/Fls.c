/**
 * @file    Fls.c
 * @brief   Fls 实现：双扇区 Flash 模拟、单作业异步执行与弱 HAL 钩子。
 */

#include "Fls.h"
#include "Det.h"

#include <string.h>

/** @brief 无作业。 */
#define FLS_JOBTYPE_NONE        ((uint8)0U)
/** @brief 读作业。 */
#define FLS_JOBTYPE_READ        ((uint8)1U)
/** @brief 写作业。 */
#define FLS_JOBTYPE_WRITE       ((uint8)2U)
/** @brief 擦除作业。 */
#define FLS_JOBTYPE_ERASE       ((uint8)3U)

/** @brief 作业已下发，等待 HAL 执行。 */
#define FLS_STATE_ISSUED        ((uint8)0U)
/** @brief HAL 已执行，等待完成确认。 */
#define FLS_STATE_ACTIVE        ((uint8)1U)

#if defined(__GNUC__)
#define FLS_WEAK                __attribute__((weak))
#else
#define FLS_WEAK
#endif

/** @brief 当前作业描述。 */
typedef struct Fls_JobType_tag {
    uint8        Type;
    uint8        State;
    uint32       Address;
    uint32       Length;
    uint8       *ReadPtr;
    const uint8 *WritePtr;
} Fls_JobType;

/** @brief 扇区地址范围。 */
typedef struct Fls_SectorRangeType_tag {
    uint32 Start;
    uint32 End;
} Fls_SectorRangeType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief 扇区边界表。 */
static const Fls_SectorRangeType Fls_SectorRanges[FLS_SECTOR_COUNT] = {
    { FLS_BASE_ADDRESS, FLS_BASE_ADDRESS + FLS_SECTOR_SIZE },
    { FLS_BASE_ADDRESS + FLS_SECTOR_SIZE, FLS_BASE_ADDRESS + FLS_TOTAL_SIZE }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/** @brief 模拟 Flash 内容。 */
static uint8 Fls_Memory[FLS_TOTAL_SIZE];
/** @brief 当前作业。 */
static Fls_JobType Fls_Job;
/** @brief 驱动状态。 */
static uint8 Fls_Status;
/** @brief 最近作业结果。 */
static uint8 Fls_JobResult;
/** @brief 首次初始化是否已完成上电擦除建模。 */
static boolean Fls_PowerOnDone;
/** @brief 驱动统计。 */
static Fls_StatisticsType Fls_Statistics;
/** @brief 驱动是否已初始化。 */
static boolean Fls_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  判断地址范围是否落在模拟 Flash 内。
 */
static boolean Fls_IsRangeValid(uint32 Address, uint32 Length)
{
    if (Address >= FLS_TOTAL_SIZE) {
        return FALSE;
    }
    if (Length > (FLS_TOTAL_SIZE - Address)) {
        return FALSE;
    }
    return TRUE;
}

/**
 * @brief  判断擦除范围是否按扇区对齐且合法。
 */
static boolean Fls_IsEraseRangeValid(uint32 Address, uint32 Length)
{
    uint32 i;

    if (Length == 0U) {
        return FALSE;
    }
    if ((Address % FLS_SECTOR_SIZE) != 0U) {
        return FALSE;
    }
    if ((Length % FLS_SECTOR_SIZE) != 0U) {
        return FALSE;
    }
    if (!Fls_IsRangeValid(Address, Length)) {
        return FALSE;
    }
    for (i = 0U; i < FLS_SECTOR_COUNT; ++i) {
        if (Fls_SectorRanges[i].Start == Address) {
            return TRUE;
        }
    }
    return FALSE;
}

/**
 * @brief  结束当前作业并记录结果。
 */
static void Fls_Complete(uint8 Result)
{
    Fls_Status = FLS_IDLE;
    Fls_JobResult = Result;
    Fls_Job.Type = FLS_JOBTYPE_NONE;
    Fls_Job.State = FLS_STATE_ISSUED;
    Fls_Job.Address = 0U;
    Fls_Job.Length = 0U;
    Fls_Job.ReadPtr = NULL_PTR;
    Fls_Job.WritePtr = NULL_PTR;
}

/**
 * @brief  登记作业。
 */
static Std_ReturnType Fls_StartJob(uint8 Type, uint32 Address, uint32 Length,
                                   uint8 *ReadPtr, const uint8 *WritePtr)
{
    if (Fls_Status == FLS_UNINIT) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Fls_Status == FLS_BUSY) {
        if (Fls_Statistics.BusyRejects < 0xFFFFFFFFUL) {
            ++Fls_Statistics.BusyRejects;
        }
        return E_NOT_OK;
    }

    Fls_Job.Type = Type;
    Fls_Job.State = FLS_STATE_ISSUED;
    Fls_Job.Address = Address;
    Fls_Job.Length = Length;
    Fls_Job.ReadPtr = ReadPtr;
    Fls_Job.WritePtr = WritePtr;

    Fls_Status = FLS_BUSY;
    Fls_JobResult = FLS_JOB_PENDING;
    return E_OK;
}

FLS_WEAK Std_ReturnType Fls_Hal_Read(uint32 Address, uint8 *Data, uint32 Length)
{
    if (Data == NULL_PTR) {
        return E_NOT_OK;
    }
    if (!Fls_IsRangeValid(Address, Length)) {
        return E_NOT_OK;
    }
    (void)memcpy(Data, &Fls_Memory[Address], (size_t)Length);
    return E_OK;
}

FLS_WEAK Std_ReturnType Fls_Hal_Write(uint32 Address, const uint8 *Data,
                                      uint32 Length)
{
    uint32 i;

    if (Data == NULL_PTR) {
        return E_NOT_OK;
    }
    if (!Fls_IsRangeValid(Address, Length)) {
        return E_NOT_OK;
    }
    /* Flash 只能把 1 编程为 0：目标位为 0 而源位为 1 视为非法写入。 */
    for (i = 0U; i < Length; ++i) {
        if ((Fls_Memory[Address + i] & Data[i]) != Data[i]) {
            return E_NOT_OK;
        }
    }
    for (i = 0U; i < Length; ++i) {
        Fls_Memory[Address + i] = (uint8)(Fls_Memory[Address + i] & Data[i]);
    }
    return E_OK;
}

FLS_WEAK Std_ReturnType Fls_Hal_GetInfo(Fls_HalInfoType *Info)
{
    if (Info == NULL_PTR) {
        return E_NOT_OK;
    }
    Info->SectorSize = FLS_SECTOR_SIZE;
    Info->SectorCount = FLS_SECTOR_COUNT;
    Info->EccSupported = 0U;
    Info->PowerLossSafe = 0U;
    Info->EccErrorCount = 0U;
    return E_OK;
}

FLS_WEAK Std_ReturnType Fls_Hal_Erase(uint32 Address, uint32 Length)
{
    if (!Fls_IsEraseRangeValid(Address, Length)) {
        return E_NOT_OK;
    }
    (void)memset(&Fls_Memory[Address], 0xFF, (size_t)Length);
    return E_OK;
}

void Fls_Init(void)
{
    if (Fls_PowerOnDone == FALSE) {
        /* 模拟器件上电后的擦除态。 */
        (void)memset(Fls_Memory, 0xFF, (size_t)FLS_TOTAL_SIZE);
        Fls_PowerOnDone = TRUE;
    }
    Fls_Job.Type = FLS_JOBTYPE_NONE;
    Fls_Job.State = FLS_STATE_ISSUED;
    Fls_Job.Address = 0U;
    Fls_Job.Length = 0U;
    Fls_Job.ReadPtr = NULL_PTR;
    Fls_Job.WritePtr = NULL_PTR;
    Fls_Status = FLS_IDLE;
    Fls_JobResult = FLS_JOB_OK;

    if (Fls_PowerOnDone == FALSE) {
        Fls_Statistics.ReadJobs = 0UL;
        Fls_Statistics.WriteJobs = 0UL;
        Fls_Statistics.EraseJobs = 0UL;
        Fls_Statistics.FailedJobs = 0UL;
        Fls_Statistics.EccErrors = 0UL;
        Fls_Statistics.BusyRejects = 0UL;
        Fls_Statistics.PowerLossEvents = 0UL;
    }
    Fls_Initialized = TRUE;
}

void Fls_DeInit(void)
{
    Fls_Job.Type = FLS_JOBTYPE_NONE;
    Fls_Job.ReadPtr = NULL_PTR;
    Fls_Job.WritePtr = NULL_PTR;
    Fls_Status = FLS_UNINIT;
    Fls_JobResult = FLS_JOB_FAILED;
    Fls_Initialized = FALSE;
}

Std_ReturnType Fls_Read(uint32 Address, uint8 *Data, uint32 Length)
{
    if (Fls_Status == FLS_UNINIT) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Length == 0U) {
        return E_OK;
    }
    if (!Fls_IsRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_RECEIVE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return Fls_StartJob(FLS_JOBTYPE_READ, Address, Length, Data, NULL_PTR);
}

Std_ReturnType Fls_Write(uint32 Address, const uint8 *Data, uint32 Length)
{
    if (Fls_Status == FLS_UNINIT) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Length == 0U) {
        return E_OK;
    }
    if (!Fls_IsRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_TRANSMIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return Fls_StartJob(FLS_JOBTYPE_WRITE, Address, Length, NULL_PTR, Data);
}

Std_ReturnType Fls_Erase(uint32 Address, uint32 Length)
{
    if (Fls_Status == FLS_UNINIT) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (!Fls_IsEraseRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return Fls_StartJob(FLS_JOBTYPE_ERASE, Address, Length, NULL_PTR, NULL_PTR);
}

uint8 Fls_GetStatus(void)
{
    return Fls_Status;
}

uint8 Fls_GetJobResult(void)
{
    if (Fls_Status == FLS_UNINIT) {
        return FLS_JOB_FAILED;
    }
    return Fls_JobResult;
}

void Fls_MainFunction(void)
{
    Std_ReturnType result = E_NOT_OK;

    if (Fls_Status != FLS_BUSY) {
        return;
    }

    if (Fls_Job.State == FLS_STATE_ISSUED) {
        switch (Fls_Job.Type) {
        case FLS_JOBTYPE_READ:
            result = Fls_Hal_Read(Fls_Job.Address, Fls_Job.ReadPtr, Fls_Job.Length);
            break;
        case FLS_JOBTYPE_WRITE:
            result = Fls_Hal_Write(Fls_Job.Address, Fls_Job.WritePtr, Fls_Job.Length);
            break;
        case FLS_JOBTYPE_ERASE:
            result = Fls_Hal_Erase(Fls_Job.Address, Fls_Job.Length);
            break;
        default:
            result = E_NOT_OK;
            break;
        }

        if (Fls_Job.Type == FLS_JOBTYPE_READ) {
            ++Fls_Statistics.ReadJobs;
        } else if (Fls_Job.Type == FLS_JOBTYPE_WRITE) {
            ++Fls_Statistics.WriteJobs;
        } else {
            ++Fls_Statistics.EraseJobs;
        }

        if (result == E_OK) {
            Fls_Job.State = FLS_STATE_ACTIVE;
        } else {
            ++Fls_Statistics.FailedJobs;
            Fls_Complete(FLS_JOB_FAILED);
        }
    } else {
        Fls_Complete(FLS_JOB_OK);
    }
}

Std_ReturnType Fls_GetStatistics(Fls_StatisticsType *Stats)
{
    if (Fls_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *Stats = Fls_Statistics;
    return E_OK;
}

void Fls_ResetStatistics(void)
{
    Fls_Statistics.ReadJobs = 0UL;
    Fls_Statistics.WriteJobs = 0UL;
    Fls_Statistics.EraseJobs = 0UL;
    Fls_Statistics.FailedJobs = 0UL;
    Fls_Statistics.EccErrors = 0UL;
    Fls_Statistics.BusyRejects = 0UL;
    Fls_Statistics.PowerLossEvents = 0UL;
}

void Fls_GetVersionInfo(Std_VersionInfoType *VersionInfo)
{
    if (VersionInfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FLS, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    VersionInfo->vendorID = SMARTCAROS_VENDOR_ID;
    VersionInfo->moduleID = BSW_MODULE_ID_FLS;
    VersionInfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    VersionInfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    VersionInfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
