/**
 * @file    LinTrcv.c
 * @brief   LinTrcv 实现：模式缓存 + 弱 HAL。
 */

#include "LinTrcv.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 LinTrcv_Mode[LINTRCV_NUM_CHANNELS];
static boolean LinTrcv_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define LINTRCV_WEAK    __attribute__((weak))
#else
#define LINTRCV_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

LINTRCV_WEAK Std_ReturnType LinTrcv_Hal_SetOpMode(uint8 channel, uint8 mode)
{
    (void)channel;
    (void)mode;
    return E_OK;
}

void LinTrcv_Init(void)
{
    uint8 ch;

    for (ch = 0U; ch < LINTRCV_NUM_CHANNELS; ++ch) {
        LinTrcv_Mode[ch] = LINTRCV_MODE_NORMAL;
    }
    LinTrcv_Initialized = TRUE;
}

Std_ReturnType LinTrcv_SetOpMode(uint8 channel, uint8 mode)
{
    if ((LinTrcv_Initialized == FALSE) ||
        (channel >= LINTRCV_NUM_CHANNELS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINTRCV, BSW_API_SET_MODE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (mode > LINTRCV_MODE_SLEEP) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINTRCV, BSW_API_SET_MODE,
                       BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }

    if (LinTrcv_Hal_SetOpMode(channel, mode) != E_OK) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINTRCV, BSW_API_SET_MODE,
                       BSW_E_INTERNAL);
        return E_NOT_OK;
    }

    LinTrcv_Mode[channel] = mode;
    return E_OK;
}

uint8 LinTrcv_GetOpMode(uint8 channel)
{
    if (channel >= LINTRCV_NUM_CHANNELS) {
        return LINTRCV_MODE_SLEEP;
    }
    return LinTrcv_Mode[channel];
}

void LinTrcv_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINTRCV, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_LINTRCV;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
