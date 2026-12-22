/**
 * @file    Det.c
 * @brief   Det 实现：环形缓冲 + 累计计数 + 回调链。
 */

#include "Det.h"
#include "Dlt.h"

#define DET_LOG_SIZE   ((uint8)16U)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Det_ErrorEntryType Det_ErrorLog[DET_LOG_SIZE];
static uint32 Det_ModuleCounts[DET_MAX_MODULE_NUM];
static uint8 Det_WriteIndex;
static uint8 Det_EntryCount;
static uint32 Det_TotalErrors;
static boolean Det_Initialized;
static Det_CallbackType Det_Callback;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define DET_WEAK    __attribute__((weak))
#else
#define DET_WEAK
#endif

/**
 * @brief  记录一条错误（内部）。
 */
static void Det_Record(uint16 ModuleId, uint8 InstanceId, uint8 ApiId, uint8 ErrorId)
{
    uint8 i;
    uint8 found = (uint8)0xFFU;

    /* 相同错误只累加计数，避免刷爆日志。 */
    for (i = 0U; i < Det_EntryCount; ++i) {
        if ((Det_ErrorLog[i].ModuleId == ModuleId) &&
            (Det_ErrorLog[i].InstanceId == InstanceId) &&
            (Det_ErrorLog[i].ApiId == ApiId) &&
            (Det_ErrorLog[i].ErrorId == ErrorId)) {
            found = i;
            break;
        }
    }

    if (found != (uint8)0xFFU) {
        if (Det_ErrorLog[found].Count < (uint32)0xFFFFFFFFUL) {
            ++Det_ErrorLog[found].Count;
        }
    } else {
        Det_ErrorLog[Det_WriteIndex].ModuleId = ModuleId;
        Det_ErrorLog[Det_WriteIndex].InstanceId = InstanceId;
        Det_ErrorLog[Det_WriteIndex].ApiId = ApiId;
        Det_ErrorLog[Det_WriteIndex].ErrorId = ErrorId;
        Det_ErrorLog[Det_WriteIndex].reserved = 0U;
        Det_ErrorLog[Det_WriteIndex].Count = 1UL;

        Det_WriteIndex = (uint8)((Det_WriteIndex + 1U) % DET_LOG_SIZE);
        if (Det_EntryCount < DET_LOG_SIZE) {
            ++Det_EntryCount;
        }
    }

    if (Det_TotalErrors < (uint32)0xFFFFFFFFUL) {
        ++Det_TotalErrors;
    }
    if (ModuleId < DET_MAX_MODULE_NUM) {
        if (Det_ModuleCounts[ModuleId] < (uint32)0xFFFFFFFFUL) {
            ++Det_ModuleCounts[ModuleId];
        }
    }
}

DET_WEAK void Det_Hal_DfxRecord(uint16 ModuleId, uint8 InstanceId,
                                uint8 ApiId, uint8 ErrorId)
{
    (void)ModuleId;
    (void)InstanceId;
    (void)ApiId;
    (void)ErrorId;
}

void Det_Init(void)
{
    uint8 i;

    for (i = 0U; i < DET_LOG_SIZE; ++i) {
        Det_ErrorLog[i].ModuleId = 0U;
        Det_ErrorLog[i].InstanceId = 0U;
        Det_ErrorLog[i].ApiId = 0U;
        Det_ErrorLog[i].ErrorId = 0U;
        Det_ErrorLog[i].reserved = 0U;
        Det_ErrorLog[i].Count = 0UL;
    }
    for (i = 0U; i < (uint8)DET_MAX_MODULE_NUM; ++i) {
        Det_ModuleCounts[i] = 0UL;
    }

    Det_WriteIndex = 0U;
    Det_EntryCount = 0U;
    Det_TotalErrors = 0UL;
    Det_Callback = NULL_PTR;
    Det_Initialized = TRUE;
}

void Det_Start(void)
{
    Det_Initialized = TRUE;
}

Std_ReturnType Det_ReportError(uint16 ModuleId, uint8 InstanceId,
                               uint8 ApiId, uint8 ErrorId)
{
    /* ModuleId 为 0 表示调用方未提供合法模块号（AUTOSAR SWS_Det_00010）。 */
    if (ModuleId == (uint16)0U) {
        return E_NOT_OK;
    }

    Det_Record(ModuleId, InstanceId, ApiId, ErrorId);
    Det_Hal_DfxRecord(ModuleId, InstanceId, ApiId, ErrorId);

    if (Det_Callback != NULL_PTR) {
        Det_Callback(ModuleId, InstanceId, ApiId, ErrorId);
    }

    if (Dlt_IsInitialized() == TRUE) {
        (void)Dlt_Log(DLT_SEVERITY_ERROR, ModuleId,
                      "Det M=%u I=%u A=%u E=%u",
                      (unsigned int)ModuleId, (unsigned int)InstanceId,
                      (unsigned int)ApiId, (unsigned int)ErrorId);
    }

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

void Det_SetCallback(Det_CallbackType callback)
{
    Det_Callback = callback;
}

void Det_RegisterCallback(Det_CallbackType callback)
{
    Det_SetCallback(callback);
}

uint32 Det_GetErrorCountAll(void)
{
    return Det_TotalErrors;
}

uint32 Det_GetModuleErrorCount(uint16 ModuleId)
{
    if (ModuleId >= DET_MAX_MODULE_NUM) {
        return 0UL;
    }
    return Det_ModuleCounts[ModuleId];
}

boolean Det_GetLastError(Det_ErrorEntryType *entry)
{
    uint8 last;

    if ((entry == NULL_PTR) || (Det_EntryCount == 0U)) {
        return FALSE;
    }

    last = (uint8)((Det_WriteIndex + DET_LOG_SIZE - 1U) % DET_LOG_SIZE);
    *entry = Det_ErrorLog[last];
    return TRUE;
}

void Det_Clear(void)
{
    Det_Init();
}
