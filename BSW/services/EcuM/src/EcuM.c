/**
 * @file    EcuM.c
 * @brief   EcuM implementation: staged PreOS/StartOS/PostOS initialization,
 *          RUN/POST_RUN arbitration, wakeup and sleep/shutdown flow.
 */

#include "EcuM.h"

#include "Det.h"
#include "SchM.h"
#include "Dio.h"
#include "Adc.h"
#include "Spi.h"
#include "Gpt.h"
#include "Fls.h"
#include "Eep.h"
#include "Fee.h"
#include "Ea.h"
#include "MemIf.h"
#include "NvM.h"
#include "Vbl.h"
#include "Crypto.h"
#include "KeyM.h"
#include "CryIf.h"
#include "Csm.h"
#include "Fvm.h"
#include "SecOC.h"
#include "IdsM.h"
#include "E2E.h"
#include "PduR.h"
#include "Com.h"
#include "IpduM.h"
#include "ComXf.h"
#include "ComM.h"
#include "Can.h"
#include "CanTrcv.h"
#include "CanIf.h"
#include "CanSM.h"
#include "CanTp.h"
#include "CanNm.h"
#include "CanTSyn.h"
#include "Lin.h"
#include "LinTrcv.h"
#include "LinIf.h"
#include "LinSM.h"
#include "LinTp.h"
#include "LinNm.h"
#include "Eth.h"
#include "EthIf.h"
#include "EthSM.h"
#include "EthTSyn.h"
#include "EthFw.h"
#include "TcpIp.h"
#include "SoAd.h"
#include "SomeIp.h"
#include "LdCom.h"
#include "Dds.h"
#include "DoIP.h"
#include "Nm.h"
#include "UdpNm.h"
#include "Pnc.h"
#include "J1939Nm.h"
#include "J1939Rm.h"
#include "OsekNM.h"
#include "J1939Tp.h"
#include "HsTp.h"
#include "Dem.h"
#include "Dcm.h"
#include "FiM.h"
#include "Dlt.h"
#include "J1939Dcm.h"
#include "BswM.h"
#include "WdgM.h"
#include "StbM.h"
#include "Tm.h"
#include "IoHwAb.h"
#include "Xcp.h"
#include "Scm.h"
#include "Dfs.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static EcuM_StateType EcuM_State;
static uint8 EcuM_RunRequests;
static uint8 EcuM_PostRunRequests;
static boolean EcuM_RunRequest;
static EcuM_ShutdownTargetType EcuM_ShutdownTarget;
static uint8 EcuM_ShutdownMode;
static EcuM_WakeupSourceType EcuM_WakeupSourceMask;
static EcuM_WakeupSourceType EcuM_WakeupValidMask;
static boolean EcuM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define ECUM_WEAK   __attribute__((weak))
#else
#define ECUM_WEAK
#endif

static boolean EcuM_IsUserValid(uint8 user)
{
    return (user < ECUM_MAX_USERS) ? TRUE : FALSE;
}

ECUM_WEAK void EcuM_Hal_StartOS(void)
{
}

ECUM_WEAK void EcuM_Hal_EnterSleep(void)
{
}

ECUM_WEAK void EcuM_Hal_ExitSleep(void)
{
}

ECUM_WEAK void EcuM_Hal_SetPeripheralClock(boolean enable)
{
    (void)enable;
}

static void EcuM_WaitNvM(void)
{
    uint16 i;

    for (i = 0U; i < (uint16)512U; ++i) {
        NvM_MainFunction();
    }
}

void EcuM_Init_PreOS(void)
{
    Det_Init();

    Dio_Init();
    Adc_Init();
    Spi_Init();
    Gpt_Init();

    (void)Fls_Init();
    (void)Eep_Init();
    (void)Fee_Init();
    (void)Ea_Init();
    (void)MemIf_Init();
    (void)NvM_Init();
    Vbl_Init();
    (void)NvM_ReadAll();

    Dfs_Init();
    WdgM_Init();
    IoHwAb_Init();
    Tm_Init();
    StbM_Init();

    EcuM_RunRequests = 0U;
    EcuM_PostRunRequests = 0U;
    EcuM_RunRequest = FALSE;
    EcuM_State = ECUM_STATE_PRE_OS;
    EcuM_Initialized = TRUE;
}

void EcuM_StartOS(void)
{
    if ((EcuM_Initialized == FALSE) ||
        (EcuM_State != ECUM_STATE_PRE_OS)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE,
                       BSW_E_PARAM_STATE);
        return;
    }
    EcuM_State = ECUM_STATE_START_OS;
    EcuM_Hal_StartOS();
}

void EcuM_Init_PostOS(void)
{
    if (EcuM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_INIT,
                       BSW_E_PARAM_UNINIT);
        return;
    }

    EcuM_State = ECUM_STATE_POST_OS;

    /* 1. Communication stack: buses, interfaces, transport, signal layers. */
    Can_Init();
    CanTrcv_Init();
    (void)CanIf_Init();
    (void)CanSM_Init();
    (void)CanTp_Init();
    (void)CanNm_Init();
    CanTSyn_Init();
    Lin_Init();
    LinTrcv_Init();
    LinIf_Init();
    LinSM_Init();
    LinTp_Init();
    LinNm_Init();
    Eth_Init();
    EthIf_Init();
    EthSM_Init();
    EthTSyn_Init();
    EthFw_Init();
    TcpIp_Init();
    SoAd_Init();
    SomeIp_Init();
    LdCom_Init();
    Dds_Init();
    Nm_Init();
    UdpNm_Init();
    J1939Nm_Init();
    J1939Rm_Init();
    OsekNM_Init();
    J1939Tp_Init();
    HsTp_Init();
    (void)PduR_Init();
    (void)Com_Init();
    (void)IpduM_Init();
    (void)ComXf_Init();
    (void)ComM_Init();
    (void)Pnc_Init();
    BswM_Init();

    /* 2. Diagnostics and fault management. */
    (void)Dem_Init();
    Dcm_Init();
    DoIP_Init();
    FiM_Init();
    Dlt_Init();
    J1939Dcm_Init();

    /* 3. Security and crypto. */
    Crypto_Init();
    KeyM_Init();
    CryIf_Init();
    Csm_Init();
    Fvm_Init();
    SecOC_Init();
    IdsM_Init();
    E2E_Init();

    /* 4. Calibration and monitoring. */
    Xcp_Init();
    Scm_Init();
    (void)Scm_BindXcp();

    (void)SchM_Init();
    Det_Start();
    (void)ComM_RequestComMode(0U, COMM_FULL_COMMUNICATION);

    EcuM_RunRequest = TRUE;
    EcuM_State = ECUM_STATE_RUN;
}

void EcuM_Init(void)
{
    EcuM_Initialized = FALSE;
    EcuM_WakeupSourceMask = 0UL;
    EcuM_WakeupValidMask = 0UL;
    EcuM_ShutdownTarget = ECUM_SHUTDOWN_TARGET_OFF;
    EcuM_ShutdownMode = 0U;
    EcuM_State = ECUM_STATE_OFF;

    EcuM_Init_PreOS();
    EcuM_StartOS();
    EcuM_Init_PostOS();
}

void EcuM_StartupTwo(void)
{
    if (EcuM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_INIT,
                       BSW_E_PARAM_UNINIT);
        return;
    }

    (void)Dem_Init();
    (void)NvM_ReadAll();
}

void EcuM_MainFunction(void)
{
    boolean runActive;

    if (EcuM_Initialized == FALSE) {
        return;
    }

    runActive = ((EcuM_RunRequest != FALSE) ||
                 (EcuM_RunRequests != 0U)) ? TRUE : FALSE;

    if ((runActive == TRUE) &&
        ((EcuM_State == ECUM_STATE_POST_RUN) ||
         (EcuM_State == ECUM_STATE_POST_OS))) {
        EcuM_State = ECUM_STATE_RUN;
        (void)BswM_RequestMode(BSWM_MODE_RUN, TRUE);
    } else if ((runActive == FALSE) && (EcuM_PostRunRequests != 0U) &&
               (EcuM_State == ECUM_STATE_RUN)) {
        EcuM_State = ECUM_STATE_POST_RUN;
        (void)BswM_RequestMode(BSWM_MODE_POST_RUN, TRUE);
    } else if ((runActive == FALSE) && (EcuM_PostRunRequests == 0U) &&
               (EcuM_State == ECUM_STATE_POST_RUN)) {
        (void)EcuM_GoDown(0U);
    } else {
        /* No state transition required. */
    }
}

Std_ReturnType EcuM_RequestRUN_User(uint8 user)
{
    if (EcuM_IsUserValid(user) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EcuM_RunRequests = (uint8)(EcuM_RunRequests | (uint8)(1U << user));
    EcuM_RunRequest = TRUE;
    return E_OK;
}

Std_ReturnType EcuM_ReleaseRUN_User(uint8 user)
{
    if (EcuM_IsUserValid(user) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EcuM_RunRequests = (uint8)(EcuM_RunRequests &
                               (uint8)~(uint8)(1U << user));
    if (EcuM_RunRequests == 0U) {
        EcuM_RunRequest = FALSE;
    }
    return E_OK;
}

Std_ReturnType EcuM_RequestRUN_Default(void)
{
    EcuM_RunRequest = TRUE;
    return E_OK;
}

Std_ReturnType EcuM_ReleaseRUN_Default(void)
{
    EcuM_RunRequest = FALSE;
    return E_OK;
}

Std_ReturnType EcuM_RequestPOST_RUN(uint8 user)
{
    if (EcuM_IsUserValid(user) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EcuM_PostRunRequests = (uint8)(EcuM_PostRunRequests |
                                   (uint8)(1U << user));
    return E_OK;
}

Std_ReturnType EcuM_ReleasePOST_RUN(uint8 user)
{
    if (EcuM_IsUserValid(user) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EcuM_PostRunRequests = (uint8)(EcuM_PostRunRequests &
                                   (uint8)~(uint8)(1U << user));
    return E_OK;
}

EcuM_StateType EcuM_GetState(void)
{
    return EcuM_State;
}

boolean EcuM_IsInitialized(void)
{
    return EcuM_Initialized;
}

Std_ReturnType EcuM_SelectShutdownTarget(EcuM_ShutdownTargetType target,
                                         uint8 mode)
{
    if (target > ECUM_SHUTDOWN_TARGET_OFF) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EcuM_ShutdownTarget = target;
    EcuM_ShutdownMode = mode;
    return E_OK;
}

Std_ReturnType EcuM_GoDown(uint8 caller)
{
    (void)caller;

    if (EcuM_Initialized == FALSE) {
        return E_NOT_OK;
    }

    if (EcuM_ShutdownTarget == ECUM_SHUTDOWN_TARGET_SLEEP) {
        EcuM_GoSleep();
        return E_OK;
    }
    (void)NvM_WriteAll();
    EcuM_WaitNvM();
    EcuM_Shutdown();
    return E_OK;
}

void EcuM_Shutdown(void)
{
    EcuM_State = ECUM_STATE_PREPARE_SLEEP;
    (void)BswM_RequestMode(BSWM_MODE_SHUTDOWN, TRUE);
    (void)ComM_RequestComMode(0U, COMM_NO_COMMUNICATION);
    EcuM_Hal_SetPeripheralClock(FALSE);

    switch (EcuM_ShutdownTarget) {
    case ECUM_SHUTDOWN_TARGET_SLEEP:
        EcuM_State = ECUM_STATE_SLEEP;
        break;
    case ECUM_SHUTDOWN_TARGET_RESET:
    case ECUM_SHUTDOWN_TARGET_OFF:
    default:
        EcuM_State = ECUM_STATE_OFF;
        break;
    }
}

void EcuM_GoSleep(void)
{
    if ((EcuM_Initialized == FALSE) ||
        ((EcuM_State != ECUM_STATE_RUN) &&
         (EcuM_State != ECUM_STATE_POST_RUN))) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE,
                       BSW_E_PARAM_STATE);
        return;
    }
    EcuM_State = ECUM_STATE_POST_RUN;
    (void)BswM_RequestMode(BSWM_MODE_POST_RUN, TRUE);
    (void)ComM_RequestComMode(0U, COMM_NO_COMMUNICATION);
    (void)Xcp_Disconnect();
    (void)NvM_WriteAll();
    EcuM_WaitNvM();
    EcuM_State = ECUM_STATE_PREPARE_SLEEP;
    EcuM_Hal_SetPeripheralClock(FALSE);
    EcuM_State = ECUM_STATE_SLEEP;
    EcuM_Hal_EnterSleep();
}

Std_ReturnType EcuM_SelectWakeupSource(EcuM_WakeupSourceType source)
{
    EcuM_WakeupValidMask |= source;
    return E_OK;
}

void EcuM_SetWakeupSource(EcuM_WakeupSourceType source)
{
    EcuM_WakeupSourceMask |= source;
    EcuM_WakeupValidMask |= source;
}

EcuM_WakeupSourceType EcuM_GetWakeupSource(void)
{
    return EcuM_WakeupSourceMask;
}

Std_ReturnType EcuM_CheckWakeup(EcuM_WakeupSourceType source)
{
    if ((source == 0UL) || ((EcuM_WakeupValidMask & source) == 0UL)) {
        return E_NOT_OK;
    }
    return E_OK;
}

boolean EcuM_IsWakeupSourceValid(EcuM_WakeupSourceType source)
{
    return ((source != 0UL) &&
            ((EcuM_WakeupValidMask & source) != 0UL)) ? TRUE : FALSE;
}

void EcuM_Wakeup(EcuM_WakeupSourceType WakeupSource)
{
    if (WakeupSource != 0UL) {
        EcuM_WakeupSourceMask |= WakeupSource;
        EcuM_WakeupValidMask |= WakeupSource;
    }
    if (EcuM_State == ECUM_STATE_SLEEP) {
        EcuM_Hal_ExitSleep();
        EcuM_Init_PreOS();
        EcuM_StartOS();
        EcuM_Init_PostOS();
    }
}

void EcuM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_ECUM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
