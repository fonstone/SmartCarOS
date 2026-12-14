/**
 * @file    CanSM.c
 * @brief   CanSM 实现：网络状态机 + 总线模式驱动。
 */

#include "CanSM.h"
#include "CanIf.h"
#include "Det.h"

#define CANSM_STARTUP_CYCLES    ((uint8)2U)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static CanSM_StateType CanSM_State[CANSM_NUM_NETWORKS];
static ComM_ModeType CanSM_Target[CANSM_NUM_NETWORKS];
static uint8 CanSM_StartupCounter[CANSM_NUM_NETWORKS];
static boolean CanSM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

void CanSM_Init(void)
{
    uint8 n;

    for (n = 0U; n < CANSM_NUM_NETWORKS; ++n) {
        CanSM_State[n] = CANSM_STATE_NO_COMMUNICATION;
        CanSM_Target[n] = COMM_NO_COMMUNICATION;
        CanSM_StartupCounter[n] = 0U;
    }
    CanSM_Initialized = TRUE;
}

void CanSM_MainFunction(void)
{
    uint8 n;
    ComM_ModeType indicated;

    if (CanSM_Initialized == FALSE) {
        return;
    }

    for (n = 0U; n < CANSM_NUM_NETWORKS; ++n) {
        switch (CanSM_State[n]) {
        case CANSM_STATE_NO_COMMUNICATION:
            if (CanSM_Target[n] != COMM_NO_COMMUNICATION) {
                (void)CanIf_SetControllerMode(n, CAN_MODE_NORMAL);
                CanSM_State[n] = CANSM_STATE_STARTUP;
                CanSM_StartupCounter[n] = 0U;
            }
            break;

        case CANSM_STATE_STARTUP:
            if (++CanSM_StartupCounter[n] >= CANSM_STARTUP_CYCLES) {
                CanSM_State[n] = (CanSM_Target[n] == COMM_SILENT_COMMUNICATION)
                                     ? CANSM_STATE_SILENT_COMMUNICATION
                                     : CANSM_STATE_FULL_COMMUNICATION;
            }
            break;

        case CANSM_STATE_FULL_COMMUNICATION:
            if (CanSM_Target[n] == COMM_NO_COMMUNICATION) {
                CanSM_State[n] = CANSM_STATE_READY_SLEEP;
            } else if (CanSM_Target[n] == COMM_SILENT_COMMUNICATION) {
                CanSM_State[n] = CANSM_STATE_SILENT_COMMUNICATION;
            } else {
                /* 保持。 */
            }
            break;

        case CANSM_STATE_SILENT_COMMUNICATION:
            if (CanSM_Target[n] == COMM_FULL_COMMUNICATION) {
                CanSM_State[n] = CANSM_STATE_FULL_COMMUNICATION;
            } else if (CanSM_Target[n] == COMM_NO_COMMUNICATION) {
                CanSM_State[n] = CANSM_STATE_READY_SLEEP;
            } else {
                /* 保持。 */
            }
            break;

        case CANSM_STATE_READY_SLEEP:
            (void)CanIf_SetControllerMode(n, CAN_MODE_SILENT);
            CanSM_State[n] = CANSM_STATE_NO_COMMUNICATION;
            break;

        case CANSM_STATE_BUS_OFF:
            (void)CanIf_SetControllerMode(n, CAN_MODE_NORMAL);
            CanSM_State[n] = CANSM_STATE_STARTUP;
            break;

        default:
            CanSM_State[n] = CANSM_STATE_NO_COMMUNICATION;
            break;
        }

        indicated = (CanSM_State[n] == CANSM_STATE_FULL_COMMUNICATION)
                        ? COMM_FULL_COMMUNICATION
                        : ((CanSM_State[n] == CANSM_STATE_SILENT_COMMUNICATION)
                               ? COMM_SILENT_COMMUNICATION
                               : COMM_NO_COMMUNICATION);
        ComM_BusSM_ModeIndication(n, indicated);
    }
}

Std_ReturnType CanSM_RequestComMode(uint8 network, ComM_ModeType mode)
{
    if ((network >= CANSM_NUM_NETWORKS) || (mode > COMM_FULL_COMMUNICATION)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANSM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    CanSM_Target[network] = mode;
    return E_OK;
}

Std_ReturnType CanSM_GetCurrentComMode(uint8 network, ComM_ModeType *mode)
{
    if ((network >= CANSM_NUM_NETWORKS) || (mode == NULL_PTR)) {
        return E_NOT_OK;
    }

    if (CanSM_State[network] == CANSM_STATE_FULL_COMMUNICATION) {
        *mode = COMM_FULL_COMMUNICATION;
    } else if (CanSM_State[network] == CANSM_STATE_SILENT_COMMUNICATION) {
        *mode = COMM_SILENT_COMMUNICATION;
    } else {
        *mode = COMM_NO_COMMUNICATION;
    }
    return E_OK;
}

void CanSM_ControllerBusOff(uint8 controller)
{
    if (controller < CANSM_NUM_NETWORKS) {
        CanSM_State[controller] = CANSM_STATE_BUS_OFF;
    }
}

void CanSM_TxTimeoutException(uint8 network)
{
    if (network < CANSM_NUM_NETWORKS) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANSM, BSW_API_TRANSMIT, BSW_E_INTERNAL);
        CanSM_State[network] = CANSM_STATE_STARTUP;
        CanSM_StartupCounter[network] = 0U;
    }
}

void CanSM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CANSM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CANSM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
