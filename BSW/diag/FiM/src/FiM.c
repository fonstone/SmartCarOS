/**
 * @file    FiM.c
 * @brief   FiM 实现：DTC 关联表 + Dem 状态查询 + 手动覆盖。
 */

#include "FiM.h"
#include "Dem.h"
#include "Det.h"

#define FIM_DTC_NONE                    ((uint32)0xFFFFFFFFUL)
#define FIM_NUM_DTC_PER_FUNCTION        ((uint8)2U)

/** @brief 功能与 DTC 的静态关联表。 */
typedef struct FiM_FunctionConfigType_tag {
    uint32 dtc[FIM_NUM_DTC_PER_FUNCTION];
} FiM_FunctionConfigType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief 16 个功能的 DTC 关联配置。 */
static const FiM_FunctionConfigType FiM_FunctionConfig[FIM_NUM_FUNCTIONS] = {
    { { 0x0A0101UL, FIM_DTC_NONE } },
    { { 0x0A0202UL, FIM_DTC_NONE } },
    { { 0x0A0303UL, 0x0B0101UL } },
    { { 0x0A0404UL, FIM_DTC_NONE } },
    { { 0x0B0101UL, FIM_DTC_NONE } },
    { { 0x0B0202UL, 0x0C0101UL } },
    { { 0x0C0101UL, FIM_DTC_NONE } },
    { { 0x0C0202UL, FIM_DTC_NONE } },
    { { 0x100101UL, 0x100202UL } },
    { { 0x100202UL, FIM_DTC_NONE } },
    { { 0x200101UL, FIM_DTC_NONE } },
    { { 0x200202UL, 0x300101UL } },
    { { 0x300101UL, FIM_DTC_NONE } },
    { { 0x300202UL, 0x400101UL } },
    { { 0x400101UL, FIM_DTC_NONE } },
    { { 0x400202UL, FIM_DTC_NONE } }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static boolean FiM_PermissionCache[FIM_NUM_FUNCTIONS];
static boolean FiM_OverrideActive[FIM_NUM_FUNCTIONS];
static boolean FiM_OverrideValue[FIM_NUM_FUNCTIONS];
static uint16 FiM_InhibitedCount;
static boolean FiM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  根据关联 DTC 的 confirmed 状态评估功能权限。
 */
static boolean FiM_Evaluate(uint16 Fid)
{
    uint8 i;
    uint8 status;

    for (i = 0U; i < FIM_NUM_DTC_PER_FUNCTION; ++i) {
        if (FiM_FunctionConfig[Fid].dtc[i] != FIM_DTC_NONE) {
            if ((Dem_GetDTCStatus(FiM_FunctionConfig[Fid].dtc[i], &status) == E_OK) &&
                ((status & DEM_STATUS_CONFIRMED_DTC) != 0U)) {
                return FALSE;
            }
        }
    }
    return TRUE;
}

/**
 * @brief  计算生效权限（手动覆盖优先）。
 */
static boolean FiM_GetEffectivePermission(uint16 Fid)
{
    if (FiM_OverrideActive[Fid] == TRUE) {
        return FiM_OverrideValue[Fid];
    }
    return FiM_Evaluate(Fid);
}

void FiM_Init(void)
{
    uint16 i;
    uint16 inhibited = 0U;

    for (i = 0U; i < (uint16)FIM_NUM_FUNCTIONS; ++i) {
        FiM_OverrideActive[i] = FALSE;
        FiM_OverrideValue[i] = TRUE;
        FiM_PermissionCache[i] = FiM_Evaluate(i);
        if (FiM_PermissionCache[i] == FALSE) {
            ++inhibited;
        }
    }
    FiM_InhibitedCount = inhibited;
    FiM_Initialized = TRUE;
}

void FiM_MainFunction(void)
{
    uint16 i;
    uint16 inhibited = 0U;

    if (FiM_Initialized == FALSE) {
        return;
    }

    for (i = 0U; i < (uint16)FIM_NUM_FUNCTIONS; ++i) {
        FiM_PermissionCache[i] = FiM_GetEffectivePermission((uint16)i);
        if (FiM_PermissionCache[i] == FALSE) {
            ++inhibited;
        }
    }
    FiM_InhibitedCount = inhibited;
}

Std_ReturnType FiM_GetFunctionPermission(uint16 Fid, boolean *Permission)
{
    if (FiM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Fid >= (uint16)FIM_NUM_FUNCTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (Permission == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    *Permission = FiM_GetEffectivePermission(Fid);
    return E_OK;
}

Std_ReturnType FiM_SetFunctionPermission(uint16 Fid, boolean Permission)
{
    if (FiM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_SET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Fid >= (uint16)FIM_NUM_FUNCTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    FiM_OverrideActive[Fid] = TRUE;
    FiM_OverrideValue[Fid] = Permission;
    FiM_PermissionCache[Fid] = Permission;
    FiM_EventStatusUpdate(0U, 0U);
    return E_OK;
}

Std_ReturnType FiM_GetFunctionStatus(uint16 Fid, uint8 *status)
{
    boolean permission;

    if (FiM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Fid >= (uint16)FIM_NUM_FUNCTIONS) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (status == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    permission = FiM_GetEffectivePermission(Fid);

    *status = (permission == TRUE) ? FIM_STATUS_PERMITTED : FIM_STATUS_INHIBITED;
    if (FiM_OverrideActive[Fid] == TRUE) {
        *status |= FIM_STATUS_OVERRIDE_ACTIVE;
    }
    return E_OK;
}

void FiM_EventStatusUpdate(Dem_EventIdType EventId, uint8 Status)
{
    uint16 i;
    uint16 inhibited = 0U;

    (void)EventId;
    (void)Status;
    if (FiM_Initialized == FALSE) {
        return;
    }
    for (i = 0U; i < (uint16)FIM_NUM_FUNCTIONS; ++i) {
        FiM_PermissionCache[i] = FiM_GetEffectivePermission(i);
        if (FiM_PermissionCache[i] == FALSE) {
            ++inhibited;
        }
    }
    FiM_InhibitedCount = inhibited;
}

Std_ReturnType FiM_GetInhibitedCount(uint16 *count)
{
    if (FiM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (count == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *count = FiM_InhibitedCount;
    return E_OK;
}

void FiM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FIM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_FIM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
