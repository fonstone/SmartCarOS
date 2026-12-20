/**
 * @file    SchM.c
 * @brief   BSW 调度器实现：统一主函数序列 + 嵌套互斥计数。
 */

#include "SchM.h"

/* 各模块主函数（弱依赖：未启用的模块不会链接进来时保持可裁剪）。 */
#include "BswM.h"
#include "Com.h"
#include "ComM.h"
#include "Dcm.h"
#include "Dem.h"
#include "EcuM.h"
#include "Nm.h"
#include "NvM.h"
#include "WdgM.h"
#include "Can.h"
#include "CanNm.h"
#include "CanSM.h"
#include "CanTp.h"
#include "CanTrcv.h"
#include "CanTSyn.h"
#include "Lin.h"
#include "LinNm.h"
#include "LinSM.h"
#include "LinTp.h"
#include "Eth.h"
#include "EthSM.h"
#include "EthTSyn.h"
#include "TcpIp.h"
#include "SoAd.h"
#include "SomeIp.h"
#include "Dds.h"
#include "DoIP.h"
#include "UdpNm.h"
#include "Pnc.h"
#include "J1939Nm.h"
#include "J1939Rm.h"
#include "J1939Tp.h"
#include "OsekNM.h"
#include "HsTp.h"
#include "IpduM.h"
#include "CryIf.h"
#include "Csm.h"
#include "Fvm.h"
#include "KeyM.h"
#include "SecOC.h"
#include "IdsM.h"
#include "FiM.h"
#include "J1939Dcm.h"
#include "Vbl.h"
#include "Dlt.h"
#include "StbM.h"
#include "Tm.h"
#include "Xcp.h"
#include "Scm.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 SchM_ExclusiveNesting;
static boolean SchM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define SCHM_WEAK   __attribute__((weak))
#else
#define SCHM_WEAK
#endif

SCHM_WEAK void SchM_Hal_EnterExclusive(SchM_ExclusiveAreaType area)
{
    (void)area;
}

SCHM_WEAK void SchM_Hal_ExitExclusive(SchM_ExclusiveAreaType area)
{
    (void)area;
}

void SchM_Init(void)
{
    SchM_ExclusiveNesting = 0U;
    SchM_Initialized = TRUE;
}

void SchM_Deinit(void)
{
    SchM_ExclusiveNesting = 0U;
    SchM_Initialized = FALSE;
}

void SchM_Enter_Exclusive(SchM_ExclusiveAreaType area)
{
    if (SchM_ExclusiveNesting == 0U) {
        SchM_Hal_EnterExclusive(area);
    }
    if (SchM_ExclusiveNesting < (uint8)0xFFU) {
        ++SchM_ExclusiveNesting;
    }
}

void SchM_Exit_Exclusive(SchM_ExclusiveAreaType area)
{
    if (SchM_ExclusiveNesting > 0U) {
        --SchM_ExclusiveNesting;
        if (SchM_ExclusiveNesting == 0U) {
            SchM_Hal_ExitExclusive(area);
        }
    }
}

void SchM_MainFunction(void)
{
    if (SchM_Initialized == FALSE) {
        return;
    }

    /* 顺序遵循 AUTOSAR BSW 调度建议：状态管理 → 通信 → 诊断 → 存储。 */
    EcuM_MainFunction();
    BswM_MainFunction();
    ComM_MainFunction();

    /* CAN / LIN / 以太网驱动与状态机。 */
    CanSM_MainFunction();
    Can_MainFunction_Write();
    Can_MainFunction_Read();
    CanTrcv_MainFunction();
    CanNm_MainFunction();
    CanTp_MainFunction();
    CanTSyn_MainFunction();
    Lin_MainFunction();
    LinSM_MainFunction();
    LinTp_MainFunction();
    LinNm_MainFunction();
    Eth_MainFunction();
    EthSM_MainFunction();
    EthTSyn_MainFunction();
    TcpIp_MainFunction();
    SoAd_MainFunction();
    SomeIp_MainFunction();
    Dds_MainFunction();
    DoIP_MainFunction();

    /* 网络管理与 J1939。 */
    Nm_MainFunction();
    UdpNm_MainFunction();
    Pnc_MainFunction();
    J1939Nm_MainFunction();
    J1939Rm_MainFunction();
    OsekNM_MainFunction();
    J1939Tp_MainFunction();
    HsTp_MainFunction();

    /* 通信服务。 */
    IpduM_MainFunctionTx();
    Com_MainFunctionTx();
    Com_MainFunctionRx();

    /* 安全与诊断。 */
    CryIf_MainFunction();
    KeyM_MainFunction();
    Csm_MainFunction();
    Fvm_MainFunction();
    SecOC_MainFunction();
    IdsM_MainFunction();
    Dcm_MainFunction();
    Dem_MainFunction();
    FiM_MainFunction();
    J1939Dcm_MainFunction();

    /* 存储与服务。 */
    NvM_MainFunction();
    Vbl_MainFunction();
    WdgM_MainFunction();
    Dlt_MainFunction();
    StbM_MainFunction();
    Tm_MainFunction();
    Xcp_MainFunction();
    Scm_MainFunction();
}
