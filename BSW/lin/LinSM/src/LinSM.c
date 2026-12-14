/**
 * @file    LinSM.c
 * @brief   LinSM 实现：NO/STARTUP/FULL/SILENT 状态机 + ComM 模式指示。
 */

#include "LinSM.h"
#include "LinIf.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static ComM_ModeType LinSM_Requested[LINSM_NUM_NETWORKS];
static LinSM_StateType LinSM_State;
static uint8 LinSM_StartupCounter;
static boolean LinSM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  计算所有逻辑网络的最大请求模式。
 */
static ComM_ModeType LinSM_RequestedMax(void)
{
    ComM_ModeType maxMode = COMM_NO_COMMUNICATION;
    uint8 network;

    for (network = 0U; network < LINSM_NUM_NETWORKS; ++network) {
        if (LinSM_Requested[network] > maxMode) {
            maxMode = LinSM_Requested[network];
        }
    }
    return maxMode;
}

/**
 * @brief  把内部状态映射为 ComM 模式。
 */
static ComM_ModeType LinSM_StateToMode(LinSM_StateType state)
{
    switch (state) {
    case LINSM_STATE_FULL_COMMUNICATION:
        return COMM_FULL_COMMUNICATION;
    case LINSM_STATE_STARTUP:
    case LINSM_STATE_SILENT_COMMUNICATION:
        return COMM_SILENT_COMMUNICATION;
    case LINSM_STATE_NO_COMMUNICATION:
    default:
        return COMM_NO_COMMUNICATION;
    }
}

void LinSM_Init(void)
{
    uint8 network;

    for (network = 0U; network < LINSM_NUM_NETWORKS; ++network) {
        LinSM_Requested[network] = COMM_NO_COMMUNICATION;
    }
    LinSM_State = LINSM_STATE_NO_COMMUNICATION;
    LinSM_StartupCounter = 0U;
    LinSM_Initialized = TRUE;
}

void LinSM_MainFunction(void)
{
    ComM_ModeType target;

    if (LinSM_Initialized == FALSE) {
        return;
    }

    target = LinSM_RequestedMax();

    switch (LinSM_State) {
    case LINSM_STATE_NO_COMMUNICATION:
        if (target != COMM_NO_COMMUNICATION) {
            (void)LinIf_SetControllerMode(LINSM_LIN_CHANNEL,
                                          LINIF_CONTROLLER_MODE_WAKEUP);
            LinSM_State = LINSM_STATE_STARTUP;
            LinSM_StartupCounter = 0U;
        }
        break;

    case LINSM_STATE_STARTUP:
        if (++LinSM_StartupCounter >= LINSM_STARTUP_CYCLES) {
            if (target == COMM_NO_COMMUNICATION) {
                (void)LinIf_SetControllerMode(LINSM_LIN_CHANNEL,
                                              LINIF_CONTROLLER_MODE_SLEEP);
                LinSM_State = LINSM_STATE_NO_COMMUNICATION;
            } else {
                (void)LinIf_SetControllerMode(LINSM_LIN_CHANNEL,
                                              LINIF_CONTROLLER_MODE_STARTED);
                LinSM_State = (target == COMM_SILENT_COMMUNICATION)
                                  ? LINSM_STATE_SILENT_COMMUNICATION
                                  : LINSM_STATE_FULL_COMMUNICATION;
            }
        }
        break;

    case LINSM_STATE_FULL_COMMUNICATION:
        if (target == COMM_NO_COMMUNICATION) {
            (void)LinIf_SetControllerMode(LINSM_LIN_CHANNEL,
                                          LINIF_CONTROLLER_MODE_SLEEP);
            LinSM_State = LINSM_STATE_NO_COMMUNICATION;
        } else if (target == COMM_SILENT_COMMUNICATION) {
            LinSM_State = LINSM_STATE_SILENT_COMMUNICATION;
        } else {
            /* 保持 FULL。 */
        }
        break;

    case LINSM_STATE_SILENT_COMMUNICATION:
        if (target == COMM_FULL_COMMUNICATION) {
            LinSM_State = LINSM_STATE_FULL_COMMUNICATION;
        } else if (target == COMM_NO_COMMUNICATION) {
            (void)LinIf_SetControllerMode(LINSM_LIN_CHANNEL,
                                          LINIF_CONTROLLER_MODE_SLEEP);
            LinSM_State = LINSM_STATE_NO_COMMUNICATION;
        } else {
            /* 保持 SILENT。 */
        }
        break;

    default:
        LinSM_State = LINSM_STATE_NO_COMMUNICATION;
        break;
    }

    ComM_BusSM_ModeIndication(LINSM_COMM_CHANNEL,
                              LinSM_StateToMode(LinSM_State));
}

Std_ReturnType LinSM_RequestComMode(uint8 network, ComM_ModeType mode)
{
    if ((LinSM_Initialized == FALSE) || (network >= LINSM_NUM_NETWORKS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINSM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (mode > COMM_FULL_COMMUNICATION) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINSM, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }

    LinSM_Requested[network] = mode;
    return E_OK;
}

Std_ReturnType LinSM_GetCurrentComMode(uint8 network, ComM_ModeType *mode)
{
    if ((network >= LINSM_NUM_NETWORKS) || (mode == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINSM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    *mode = LinSM_StateToMode(LinSM_State);
    return E_OK;
}

void LinSM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LINSM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_LINSM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
