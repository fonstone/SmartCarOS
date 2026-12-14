/**
 * @file    CanTrcv.c
 * @brief   CanTrcv 实现：模式缓存 + 弱 HAL。
 */

#include "CanTrcv.h"
#include "Det.h"

#define CANTRCV_NUM_DEVICES ((uint8)BSW_CFG_CAN_MAX_CONTROLLER)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static CanTrcv_OpModeType CanTrcv_Mode[CANTRCV_NUM_DEVICES];
static uint8 CanTrcv_WakeupReason[CANTRCV_NUM_DEVICES];
static boolean CanTrcv_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define CANTRCV_WEAK    __attribute__((weak))
#else
#define CANTRCV_WEAK
#endif

CANTRCV_WEAK Std_ReturnType CanTrcv_Hal_SetOpMode(uint8 transceiver,
                                                  CanTrcv_OpModeType mode)
{
    (void)transceiver;
    (void)mode;
    return E_OK;
}

void CanTrcv_Init(void)
{
    uint8 i;

    for (i = 0U; i < CANTRCV_NUM_DEVICES; ++i) {
        CanTrcv_Mode[i] = CANTRCV_MODE_NORMAL;
        CanTrcv_WakeupReason[i] = 0U;
    }
    CanTrcv_Initialized = TRUE;
}

Std_ReturnType CanTrcv_SetOpMode(uint8 transceiver, CanTrcv_OpModeType mode)
{
    if ((transceiver >= CANTRCV_NUM_DEVICES) || (mode > CANTRCV_MODE_SLEEP) ||
        (CanTrcv_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CAN, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    if (CanTrcv_Hal_SetOpMode(transceiver, mode) != E_OK) {
        return E_NOT_OK;
    }
    CanTrcv_Mode[transceiver] = mode;
    return E_OK;
}

CanTrcv_OpModeType CanTrcv_GetOpMode(uint8 transceiver)
{
    if (transceiver >= CANTRCV_NUM_DEVICES) {
        return CANTRCV_MODE_SLEEP;
    }
    return CanTrcv_Mode[transceiver];
}

uint8 CanTrcv_GetBusWuReason(uint8 transceiver)
{
    if (transceiver >= CANTRCV_NUM_DEVICES) {
        return 0U;
    }
    return CanTrcv_WakeupReason[transceiver];
}

void CanTrcv_MainFunction(void)
{
    /* 收发器状态由中断/唤醒事件驱动，主函数保留用于故障恢复。 */
}

void CanTrcv_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CAN, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CAN;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
