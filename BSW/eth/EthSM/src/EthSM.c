/**
 * @file    EthSM.c
 * @brief   EthSM 实现：网络状态机 + 控制器状态/链路管理 + ComM 上报。
 */

#include "EthSM.h"
#include "EthIf.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static EthSM_StateType EthSM_State[ETHSM_NUM_NETWORKS];
static ComM_ModeType EthSM_Target[ETHSM_NUM_NETWORKS];
static ComM_ModeType EthSM_Indicated[ETHSM_NUM_NETWORKS];
static uint8 EthSM_StartupCounter[ETHSM_NUM_NETWORKS];
static Eth_ModeType EthSM_ControllerMode[ETHSM_NUM_CONTROLLERS];
static EthSM_ControllerStateType EthSM_ControllerState[ETHSM_NUM_CONTROLLERS];
static boolean EthSM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  网络到控制器的映射。
 */
static uint8 EthSM_ControllerOfNetwork(uint8 network)
{
    if (network == ETHSM_PRIMARY_NETWORK) {
        return 0U;
    }
    return (uint8)(network % ETHSM_NUM_CONTROLLERS);
}

/**
 * @brief  状态到 ComM 模式的映射。
 */
static ComM_ModeType EthSM_ComModeOfState(EthSM_StateType state)
{
    if (state == ETHSM_STATE_FULL_COMMUNICATION) {
        return COMM_FULL_COMMUNICATION;
    }
    if (state == ETHSM_STATE_SILENT_COMMUNICATION) {
        return COMM_SILENT_COMMUNICATION;
    }
    return COMM_NO_COMMUNICATION;
}

void EthSM_Init(void)
{
    uint8 n;
    uint8 c;

    EthIf_Init();

    for (n = 0U; n < ETHSM_NUM_NETWORKS; ++n) {
        EthSM_State[n] = ETHSM_STATE_NO_COMMUNICATION;
        EthSM_Target[n] = COMM_NO_COMMUNICATION;
        EthSM_Indicated[n] = COMM_NO_COMMUNICATION;
        EthSM_StartupCounter[n] = 0U;
    }
    for (c = 0U; c < ETHSM_NUM_CONTROLLERS; ++c) {
        (void)EthIf_SetControllerMode(c, ETH_MODE_DOWN);
        EthSM_ControllerMode[c] = ETH_MODE_DOWN;
        EthSM_ControllerState[c] = ETHSM_CTRL_OFF;
    }
    EthSM_Initialized = TRUE;
}

/**
 * @brief  推进某控制器状态（链路轮询 + 模式切换 + Det 上报）。
 */
static void EthSM_UpdateController(uint8 c, ComM_ModeType effective)
{
    Eth_ModeType requested;
    boolean linkUp;
    EthSM_ControllerStateType previous = EthSM_ControllerState[c];

    requested = (effective == COMM_NO_COMMUNICATION) ? ETH_MODE_DOWN
                                                     : ETH_MODE_ACTIVE;

    if (requested == ETH_MODE_DOWN) {
        if (EthSM_ControllerMode[c] != ETH_MODE_DOWN) {
            if (EthIf_SetControllerMode(c, ETH_MODE_DOWN) == E_OK) {
                EthSM_ControllerMode[c] = ETH_MODE_DOWN;
            }
        }
        EthSM_ControllerState[c] = ETHSM_CTRL_OFF;
        return;
    }

    if (EthSM_ControllerMode[c] != ETH_MODE_ACTIVE) {
        if (EthIf_SetControllerMode(c, ETH_MODE_ACTIVE) == E_OK) {
            EthSM_ControllerMode[c] = ETH_MODE_ACTIVE;
            EthSM_ControllerState[c] = ETHSM_CTRL_READY;
        } else {
            return;
        }
    }

    linkUp = (EthIf_GetLinkState(c) == TRUE) ? TRUE : FALSE;
    if (linkUp == TRUE) {
        EthSM_ControllerState[c] = ETHSM_CTRL_ACTIVE;
    } else {
        EthSM_ControllerState[c] = ETHSM_CTRL_LINK_DOWN;
        if (previous != ETHSM_CTRL_LINK_DOWN) {
            BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_MAIN_FUNCTION,
                           BSW_E_INTERNAL);
        }
    }
}

void EthSM_MainFunction(void)
{
    uint8 n;
    uint8 c;
    ComM_ModeType mode;
    ComM_ModeType effective;

    if (EthSM_Initialized == FALSE) {
        return;
    }

    /* 1. 推进每个网络的状态机。 */
    for (n = 0U; n < ETHSM_NUM_NETWORKS; ++n) {
        switch (EthSM_State[n]) {
        case ETHSM_STATE_NO_COMMUNICATION:
            if (EthSM_Target[n] != COMM_NO_COMMUNICATION) {
                EthSM_StartupCounter[n] = 0U;
                EthSM_State[n] = ETHSM_STATE_STARTUP;
            }
            break;

        case ETHSM_STATE_STARTUP:
            if (EthSM_Target[n] == COMM_NO_COMMUNICATION) {
                EthSM_State[n] = ETHSM_STATE_NO_COMMUNICATION;
            } else if (++EthSM_StartupCounter[n] >= ETHSM_STARTUP_CYCLES) {
                EthSM_State[n] = (EthSM_Target[n] == COMM_SILENT_COMMUNICATION)
                                     ? ETHSM_STATE_SILENT_COMMUNICATION
                                     : ETHSM_STATE_FULL_COMMUNICATION;
            } else {
                /* 启动等待。 */
            }
            break;

        case ETHSM_STATE_FULL_COMMUNICATION:
            if (EthSM_Target[n] == COMM_NO_COMMUNICATION) {
                EthSM_State[n] = ETHSM_STATE_NO_COMMUNICATION;
            } else if (EthSM_Target[n] == COMM_SILENT_COMMUNICATION) {
                EthSM_State[n] = ETHSM_STATE_SILENT_COMMUNICATION;
            } else {
                /* 保持。 */
            }
            break;

        case ETHSM_STATE_SILENT_COMMUNICATION:
            if (EthSM_Target[n] == COMM_NO_COMMUNICATION) {
                EthSM_State[n] = ETHSM_STATE_NO_COMMUNICATION;
            } else if (EthSM_Target[n] == COMM_FULL_COMMUNICATION) {
                EthSM_State[n] = ETHSM_STATE_FULL_COMMUNICATION;
            } else {
                /* 保持。 */
            }
            break;

        default:
            EthSM_State[n] = ETHSM_STATE_NO_COMMUNICATION;
            break;
        }
    }

    /* 2. 按控制器仲裁最高模式并推进控制器/链路状态。 */
    for (c = 0U; c < ETHSM_NUM_CONTROLLERS; ++c) {
        effective = COMM_NO_COMMUNICATION;
        for (n = 0U; n < ETHSM_NUM_NETWORKS; ++n) {
            if (EthSM_ControllerOfNetwork(n) == c) {
                mode = EthSM_ComModeOfState(EthSM_State[n]);
                if (mode > effective) {
                    effective = mode;
                }
            }
        }
        EthSM_UpdateController(c, effective);
    }

    /* 3. 模式变化时上报 ComM。 */
    for (n = 0U; n < ETHSM_NUM_NETWORKS; ++n) {
        mode = EthSM_ComModeOfState(EthSM_State[n]);
        if (mode != EthSM_Indicated[n]) {
            EthSM_Indicated[n] = mode;
            ComM_BusSM_ModeIndication(n, mode);
        }
    }
}

Std_ReturnType EthSM_RequestComMode(uint8 network, ComM_ModeType mode)
{
    if (EthSM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_SET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (network >= ETHSM_NUM_NETWORKS) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (mode > COMM_FULL_COMMUNICATION) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }

    EthSM_Target[network] = mode;
    return E_OK;
}

Std_ReturnType EthSM_GetCurrentComMode(uint8 network, ComM_ModeType *mode)
{
    if (network >= ETHSM_NUM_NETWORKS) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (mode == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *mode = EthSM_ComModeOfState(EthSM_State[network]);
    return E_OK;
}

Std_ReturnType EthSM_GetState(uint8 network, EthSM_StateType *state)
{
    if (network >= ETHSM_NUM_NETWORKS) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (state == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *state = EthSM_State[network];
    return E_OK;
}

Std_ReturnType EthSM_GetControllerState(uint8 controller,
                                        EthSM_ControllerStateType *state)
{
    if (controller >= ETHSM_NUM_CONTROLLERS) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (state == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *state = EthSM_ControllerState[controller];
    return E_OK;
}

void EthSM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHSM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_ETHSM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
