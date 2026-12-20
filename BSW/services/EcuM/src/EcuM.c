/**
 * @file    EcuM.c
 * @brief   EcuM 实现：初始化时序 + RUN/POST_RUN 仲裁 + 关机。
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

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static EcuM_StateType EcuM_State;
static uint8 EcuM_RunRequests;
static uint8 EcuM_PostRunRequests;
static EcuM_ShutdownTargetType EcuM_ShutdownTarget;
static uint8 EcuM_ShutdownMode;
static EcuM_WakeupSourceType EcuM_SelectedWakeupSources;
static boolean EcuM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/**
 * @brief  检查用户号合法性。
 */
static boolean EcuM_IsUserValid(uint8 user)
{
    return (user < ECUM_MAX_USERS) ? TRUE : FALSE;
}

void EcuM_Init(void)
{
    Det_Init();

    /* MCAL：GPIO/ADC/SPI/定时器先就绪。 */
    Dio_Init();
    Adc_Init();
    Spi_Init();
    Gpt_Init();

    /* 存储栈：Fls/Eep → Fee/Ea → MemIf → NvM → Vbl。 */
    (void)Fls_Init();
    (void)Eep_Init();
    (void)Fee_Init();
    (void)Ea_Init();
    (void)MemIf_Init();
    (void)NvM_Init();
    Vbl_Init();

    /* 安全栈：算法 → 密钥 → 接口 → 服务 → 新鲜度/安全报文/入侵检测/E2E。 */
    Crypto_Init();
    KeyM_Init();
    CryIf_Init();
    Csm_Init();
    Fvm_Init();
    SecOC_Init();
    IdsM_Init();
    E2E_Init();

    /* 通信核心：路由 → Com → 复用/转换 → 模式管理。 */
    (void)PduR_Init();
    (void)Com_Init();
    (void)IpduM_Init();
    (void)ComXf_Init();
    (void)ComM_Init();
    (void)Pnc_Init();

    /* CAN：控制器 → 收发器 → 接口 → 状态机 → 传输层 → NM/时间同步。 */
    Can_Init();
    CanTrcv_Init();
    (void)CanIf_Init();
    (void)CanSM_Init();
    (void)CanTp_Init();
    (void)CanNm_Init();
    CanTSyn_Init();

    /* LIN：控制器 → 收发器 → 接口 → 状态机 → 传输层 → NM。 */
    Lin_Init();
    LinTrcv_Init();
    LinIf_Init();
    LinSM_Init();
    LinTp_Init();
    LinNm_Init();

    /* 以太网：控制器 → 接口 → 状态机 → 时间同步/转发 → 协议栈。 */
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
    DoIP_Init();

    /* 网络管理与 J1939。 */
    Nm_Init();
    UdpNm_Init();
    J1939Nm_Init();
    J1939Rm_Init();
    OsekNM_Init();
    J1939Tp_Init();
    HsTp_Init();

    /* 诊断与服务层。 */
    Dcm_Init();
    FiM_Init();
    Dlt_Init();
    J1939Dcm_Init();
    WdgM_Init();
    StbM_Init();
    Tm_Init();
    IoHwAb_Init();
    BswM_Init();

    /* 标定与监控。 */
    Xcp_Init();
    Scm_Init();
    (void)Scm_BindXcp();

    (void)SchM_Init();
    Det_Start();

    EcuM_RunRequests = 0U;
    EcuM_PostRunRequests = 0U;
    EcuM_ShutdownTarget = ECUM_SHUTDOWN_TARGET_OFF;
    EcuM_ShutdownMode = 0U;
    EcuM_SelectedWakeupSources = 0UL;
    EcuM_State = ECUM_STATE_STARTUP;
    EcuM_Initialized = TRUE;
}

void EcuM_StartupTwo(void)
{
    if (EcuM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_INIT, BSW_E_PARAM_UNINIT);
        return;
    }

    /* PostOS：Dem 初始化会触发 DTC 块 ReadAll。 */
    (void)Dem_Init();
    (void)NvM_ReadAll();
}

void EcuM_MainFunction(void)
{
    if (EcuM_Initialized == FALSE) {
        return;
    }

    if ((EcuM_RunRequests != 0U) && (EcuM_State != ECUM_STATE_RUN)) {
        EcuM_State = ECUM_STATE_RUN;
        (void)BswM_RequestMode(0U, 1U);   /* RUN 模式 */
    } else if ((EcuM_RunRequests == 0U) && (EcuM_PostRunRequests != 0U) &&
               (EcuM_State == ECUM_STATE_RUN)) {
        EcuM_State = ECUM_STATE_POST_RUN;
    } else if ((EcuM_RunRequests == 0U) && (EcuM_PostRunRequests == 0U) &&
               (EcuM_State == ECUM_STATE_POST_RUN)) {
        (void)EcuM_GoDown(0U);
    } else {
        /* 无状态变化。 */
    }
}

Std_ReturnType EcuM_RequestRUN(uint8 user)
{
    if (EcuM_IsUserValid(user) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EcuM_RunRequests = (uint8)(EcuM_RunRequests | (uint8)(1U << user));
    return E_OK;
}

Std_ReturnType EcuM_ReleaseRUN(uint8 user)
{
    if (EcuM_IsUserValid(user) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EcuM_RunRequests = (uint8)(EcuM_RunRequests & (uint8)~(uint8)(1U << user));
    return E_OK;
}

Std_ReturnType EcuM_RequestPOST_RUN(uint8 user)
{
    if (EcuM_IsUserValid(user) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EcuM_PostRunRequests = (uint8)(EcuM_PostRunRequests | (uint8)(1U << user));
    return E_OK;
}

Std_ReturnType EcuM_ReleasePOST_RUN(uint8 user)
{
    if (EcuM_IsUserValid(user) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    EcuM_PostRunRequests = (uint8)(EcuM_PostRunRequests & (uint8)~(uint8)(1U << user));
    return E_OK;
}

EcuM_StateType EcuM_GetState(void)
{
    return EcuM_State;
}

Std_ReturnType EcuM_SelectShutdownTarget(EcuM_ShutdownTargetType target,
                                         uint8 mode)
{
    if (target > ECUM_SHUTDOWN_TARGET_OFF) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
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

    (void)NvM_WriteAll();
    EcuM_Shutdown();
    return E_OK;
}

void EcuM_Shutdown(void)
{
    EcuM_State = ECUM_STATE_SHUTDOWN;

    (void)BswM_RequestMode(0U, 2U);   /* SHUTDOWN 模式 */
    (void)ComM_RequestComMode(0U, 0U); /* NO_COMMUNICATION */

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

Std_ReturnType EcuM_SelectWakeupSource(EcuM_WakeupSourceType source)
{
    EcuM_SelectedWakeupSources |= source;
    return E_OK;
}

Std_ReturnType EcuM_CheckWakeup(EcuM_WakeupSourceType source)
{
    if ((EcuM_SelectedWakeupSources & source) == 0UL) {
        return E_NOT_OK;
    }
    return E_OK;
}

boolean EcuM_IsWakeupSourceValid(EcuM_WakeupSourceType source)
{
    return ((EcuM_SelectedWakeupSources & source) != 0UL) ? TRUE : FALSE;
}

void EcuM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ECUM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_ECUM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
