/**
 * @file    test_nm_stack.c
 * @brief   BSW 网络管理栈补全测试（Pnc/Nm/CanNm/UdpNm/LinNm/J1939Nm/Rm/OsekNM）。
 */

#include "test_framework.h"

#include <string.h>

#include "Det.h"
#include "ComM.h"
#include "Pnc.h"
#include "Nm.h"
#include "CanNm.h"
#include "UdpNm.h"
#include "LinNm.h"
#include "J1939Nm.h"
#include "J1939Rm.h"
#include "OsekNM.h"
#include "SomeIp.h"

static uint32 Test_J1939RmTxCount;
static uint32 Test_J1939RmLastPgn;

Std_ReturnType J1939Rm_Hal_Transmit(uint32 pgn, uint8 priority,
                                    uint8 destination, const uint8 *data,
                                    uint8 length)
{
    (void)priority;
    (void)destination;
    (void)data;
    (void)length;
    ++Test_J1939RmTxCount;
    Test_J1939RmLastPgn = pgn;
    return E_OK;
}

/**
 * @brief  PNC 三态状态机、PN 向量、跨总线映射与远端请求超时。
 */
static void test_pnc_state_vector_gateway(void)
{
    uint8 vector[PNC_PN_VECTOR_BYTES];
    uint8 mask = 0U;
    uint8 bitPos = 0xFFU;
    ComM_ModeType mode = COMM_NO_COMMUNICATION;
    Pnc_StatisticsType stats;
    uint8 i;

    TEST_BEGIN("PNC state machine / PN vector / gateway mapping");

    Det_Init();
    ComM_Init();
    TEST_ASSERT_EQ(E_OK, Pnc_Init());
    TEST_ASSERT_EQ(E_OK, Pnc_SetPrepareSleepTime(2U));
    TEST_ASSERT_EQ(E_OK, Pnc_SetRemoteTimeout(3U));
    /* PNC 0 同时映射通道 0/1 的 PN bit0，实现跨总线同步。 */
    TEST_ASSERT_EQ(E_OK, Pnc_SetChannelMapping(0U, 0x03U, 0U));
    TEST_ASSERT_EQ(E_OK, Pnc_GetMappedChannels(0U, &mask, &bitPos));
    TEST_ASSERT_EQ(0x03U, mask);
    TEST_ASSERT_EQ(0U, bitPos);

    TEST_ASSERT_EQ(PNC_STATE_INACTIVE, Pnc_GetState(0U));
    TEST_ASSERT_EQ(E_OK, Pnc_Request(0U));
    TEST_ASSERT_EQ(PNC_STATE_ACTIVE, Pnc_GetState(0U));
    (void)memset(vector, 0, sizeof(vector));
    Pnc_CalcTxPnVector(0U, vector);
    TEST_ASSERT_EQ(0x01U, vector[0]);
    (void)memset(vector, 0, sizeof(vector));
    Pnc_CalcTxPnVector(1U, vector);
    TEST_ASSERT_EQ(0x01U, vector[0]);
    ComM_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(1U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);

    /* 释放 -> PREPARE_SLEEP -> INACTIVE，并释放 ComM 通道。 */
    TEST_ASSERT_EQ(E_OK, Pnc_Release(0U));
    TEST_ASSERT_EQ(PNC_STATE_PREPARE_SLEEP, Pnc_GetState(0U));
    Pnc_MainFunction();
    TEST_ASSERT_EQ(PNC_STATE_PREPARE_SLEEP, Pnc_GetState(0U));
    Pnc_MainFunction();
    TEST_ASSERT_EQ(PNC_STATE_INACTIVE, Pnc_GetState(0U));
    (void)memset(vector, 0, sizeof(vector));
    Pnc_CalcTxPnVector(0U, vector);
    TEST_ASSERT_EQ(0x00U, vector[0]);
    ComM_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_NO_COMMUNICATION, mode);

    /* 远端 PN 向量在通道 1 上激活 PNC，通道 0 的发送向量同步置位。 */
    vector[0] = 0x01U;
    TEST_ASSERT_EQ(E_OK, Pnc_ParseRxPnVector(1U, vector));
    TEST_ASSERT_EQ(PNC_STATE_ACTIVE, Pnc_GetState(0U));
    (void)memset(vector, 0, sizeof(vector));
    Pnc_CalcTxPnVector(0U, vector);
    TEST_ASSERT_EQ(0x01U, vector[0]);

    /* 远端请求超时后经 PREPARE_SLEEP 回到 INACTIVE。 */
    for (i = 0U; i < 10U; ++i) {
        Pnc_MainFunction();
    }
    TEST_ASSERT_EQ(PNC_STATE_INACTIVE, Pnc_GetState(0U));
    TEST_ASSERT_EQ(E_OK, Pnc_GetStatistics(&stats));
    TEST_ASSERT(stats.Activations >= 2UL);
    TEST_ASSERT(stats.RemoteWakeups >= 1UL);
    TEST_ASSERT(stats.Sleeps >= 2UL);
}

/**
 * @brief  通用 Nm 五态状态机、超时、节点监控与 PDU/PNC。
 */
static void test_generic_nm_state_machine(void)
{
    uint8 rxPdu[10] = { 0x04U, 0x55U, 0U, 0U, 0U, 0U,
                        0U, 0U, 0U, 0x01U };
    uint8 user[4] = { 0x11U, 0x22U, 0x33U, 0x44U };
    uint8 pdu[12];
    uint8 pduLen = 0U;
    PduInfoType info;
    ComM_ModeType mode = COMM_NO_COMMUNICATION;
    Nm_StatisticsType stats;
    uint8 i;

    TEST_BEGIN("Generic Nm state machine / node / PNC");

    Det_Init();
    ComM_Init();
    Nm_Init();
    TEST_ASSERT_EQ(NM_STATE_BUS_SLEEP, Nm_GetState(0U));
    info.SduDataPtr = rxPdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 10U;
    TEST_ASSERT_EQ(E_OK, Nm_SetPncFilterMask(0U, 0xFFFFFFFFUL));
    Nm_RxIndication(0U, &info);
    Nm_MainFunction();
    TEST_ASSERT_EQ(NM_STATE_NORMAL, Nm_GetState(0U));
    TEST_ASSERT(Nm_IsNodeOnline(0U, 0x55U) == TRUE);
    TEST_ASSERT_EQ(1UL, Nm_GetPncVector(0U));
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);

    TEST_ASSERT_EQ(E_OK, Nm_NetworkRequest(1U));
    Nm_MainFunction();
    TEST_ASSERT_EQ(NM_STATE_NORMAL, Nm_GetState(1U));
    TEST_ASSERT_EQ(E_OK, Nm_SetNodeAddress(1U, 0x61U));
    TEST_ASSERT_EQ(0x61U, Nm_GetNodeAddress(1U));
    TEST_ASSERT_EQ(E_OK, Nm_SetUserData(1U, user, 4U));
    TEST_ASSERT_EQ(E_OK, Nm_GetPduData(1U, pdu, &pduLen));
    TEST_ASSERT_EQ(10U, pduLen);
    TEST_ASSERT_EQ(0x61U, pdu[1]);
    TEST_ASSERT_MEM(user, &pdu[2], 4U);

    /* 接收报文不得覆盖本地发送用户数据。 */
    info.SduDataPtr = rxPdu;
    info.SduLength = 10U;
    Nm_RxIndication(1U, &info);
    TEST_ASSERT_EQ(E_OK, Nm_GetPduData(1U, pdu, &pduLen));
    TEST_ASSERT_MEM(user, &pdu[2], 4U);

    /* 释放网络 -> READY_SLEEP -> PREPARE -> READY_BUS_SLEEP -> BUS_SLEEP。 */
    TEST_ASSERT_EQ(E_OK, Nm_NetworkRelease(1U));
    Nm_MainFunction();
    TEST_ASSERT_EQ(NM_STATE_READY_SLEEP, Nm_GetState(1U));
    for (i = 0U; i < 150U; ++i) {
        Nm_MainFunction();
    }
    TEST_ASSERT_EQ(NM_STATE_PREPARE_BUS_SLEEP, Nm_GetState(1U));
    Nm_MainFunction();
    TEST_ASSERT_EQ(NM_STATE_READY_BUS_SLEEP, Nm_GetState(1U));
    for (i = 0U; i < 151U; ++i) {
        Nm_MainFunction();
    }
    TEST_ASSERT_EQ(NM_STATE_BUS_SLEEP, Nm_GetState(1U));

    /* 报文超时：保持网络请求但超时未收到 NM 报文触发 READY_SLEEP。 */
    TEST_ASSERT_EQ(E_OK, Nm_NetworkRequest(2U));
    Nm_MainFunction();
    for (i = 0U; i < 200U; ++i) {
        Nm_MainFunctionChannel(2U);
    }
    TEST_ASSERT_EQ(NM_STATE_READY_SLEEP, Nm_GetState(2U));
    TEST_ASSERT_EQ(E_OK, Nm_GetStatistics(&stats));
    TEST_ASSERT(stats.MessageTimeouts >= 1UL);
    TEST_ASSERT(stats.TxFrames >= 1UL);
}

/**
 * @brief  CanNm 控制字节/节点 ID/PN 向量、重复报文与节点就绪。
 */
static void test_can_nm_pdu_and_states(void)
{
    uint8 pdu[8];
    uint8 len = 0U;
    uint8 user[2] = { 0xA1U, 0xB2U };
    uint8 rxPdu[8] = { 0x05U, 0x33U, 0U, 0U, 0U, 0U, 0x00U, 0x01U };
    PduInfoType info;
    CanNm_StatisticsType stats;
    uint8 i;

    TEST_BEGIN("CanNm PDU / repeat phase / node ready");

    Det_Init();
    ComM_Init();
    CanNm_Init();
    TEST_ASSERT_EQ(E_OK, CanNm_SetNodeId(0U, 0x21U));
    TEST_ASSERT_EQ(0x21U, CanNm_GetNodeId(0U));
    TEST_ASSERT_EQ(E_OK, CanNm_SetUserData(0U, user, 2U));
    TEST_ASSERT_EQ(E_OK, CanNm_NetworkRequest(0U));
    CanNm_MainFunction();
    TEST_ASSERT_EQ(CANNM_STATE_NORMAL, CanNm_GetState(0U));
    for (i = 0U; i < 10U; ++i) {
        CanNm_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, CanNm_GetPduData(0U, pdu, &len));
    TEST_ASSERT_EQ(8U, len);
    TEST_ASSERT_EQ(0x01U, (uint8)(pdu[0] & 0x01U));
    TEST_ASSERT_EQ(0x21U, pdu[1]);
    TEST_ASSERT_MEM(user, &pdu[2], 2U);
    TEST_ASSERT_EQ(E_OK, CanNm_GetStatistics(&stats));
    TEST_ASSERT(stats.TxFrames >= 1UL);

    /* 重复阶段 3 帧（100/200/300ms），之后未到 500ms 周期不得额外发送。 */
    {
        uint32 txAfter10 = stats.TxFrames;

        for (i = 0U; i < 30U; ++i) {
            CanNm_MainFunction();
        }
        TEST_ASSERT_EQ(E_OK, CanNm_GetStatistics(&stats));
        TEST_ASSERT_EQ(txAfter10 + 2UL, stats.TxFrames);
    }

    info.SduDataPtr = rxPdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 8U;
    CanNm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1UL, CanNm_GetPncVector(0U));
    TEST_ASSERT(CanNm_IsNodeOnline(0U, 0x33U) == TRUE);
    TEST_ASSERT_EQ(E_OK, CanNm_GetPduData(0U, pdu, &len));
    TEST_ASSERT_MEM(user, &pdu[2], 2U);

    /* 远端节点已 ReadySleep 且本地释放 -> 快速休眠。 */
    TEST_ASSERT_EQ(E_OK, CanNm_NetworkRelease(0U));
    CanNm_MainFunction();
    TEST_ASSERT_EQ(CANNM_STATE_PREPARE_BUS_SLEEP, CanNm_GetState(0U));
    CanNm_MainFunction();
    TEST_ASSERT_EQ(CANNM_STATE_READY_BUS_SLEEP, CanNm_GetState(0U));
    for (i = 0U; i < 151U; ++i) {
        CanNm_MainFunction();
    }
    TEST_ASSERT_EQ(CANNM_STATE_BUS_SLEEP, CanNm_GetState(0U));

    /* 无远端就绪节点时释放后按报文超时进入 READY_SLEEP。 */
    TEST_ASSERT_EQ(E_OK, CanNm_NetworkRequest(1U));
    CanNm_MainFunction();
    TEST_ASSERT_EQ(CANNM_STATE_NORMAL, CanNm_GetState(1U));
    TEST_ASSERT_EQ(E_OK, CanNm_NetworkRelease(1U));
    for (i = 0U; i < 200U; ++i) {
        CanNm_MainFunction();
    }
    TEST_ASSERT_EQ(CANNM_STATE_READY_SLEEP, CanNm_GetState(1U));
}

/**
 * @brief  UdpNm 10 字节标准 PDU、重复报文/超时、PNC 与 ComM。
 */
static void test_udp_nm_pdu_timing_pnc(void)
{
    uint8 pdu[12];
    uint8 len = 0U;
    uint8 user[4] = { 1U, 2U, 3U, 4U };
    uint8 rxPdu[10] = { 0x02U, 0x44U, 0U, 0U, 0U, 0U,
                        0U, 0U, 0U, 0x01U };
    PduInfoType info;
    UdpNm_StatisticsType stats;
    SomeIp_StatisticsType sdStats;
    uint8 i;

    TEST_BEGIN("UdpNm PDU / repeat / PNC");

    Det_Init();
    ComM_Init();
    SomeIp_Init();
    UdpNm_Init();
    TEST_ASSERT_EQ(E_OK, UdpNm_SetNodeId(0U, 0x31U));
    TEST_ASSERT_EQ(0x31U, UdpNm_GetNodeId(0U));
    TEST_ASSERT_EQ(E_OK, UdpNm_SetUserData(0U, user, 4U));
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRequest(0U));
    UdpNm_MainFunction();
    TEST_ASSERT_EQ(UDPNM_STATE_NORMAL, UdpNm_GetState(0U));
    for (i = 0U; i < 10U; ++i) {
        UdpNm_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, UdpNm_GetPduData(0U, pdu, &len));
    TEST_ASSERT_EQ(10U, len);
    TEST_ASSERT_EQ(0x01U, (uint8)(pdu[0] & 0x01U));
    TEST_ASSERT_EQ(0x31U, pdu[1]);
    TEST_ASSERT_MEM(user, &pdu[2], 4U);
    TEST_ASSERT_EQ(E_OK, UdpNm_GetStatistics(&stats));
    TEST_ASSERT(stats.TxFrames >= 1UL);

    /* PNC 激活/取消与 SOME/IP-SD Offer/StopOffer 联动，且不覆盖本地用户数据。 */
    TEST_ASSERT_EQ(E_OK, UdpNm_SetPncSdMapping(0U, 0x01UL, 0x2222U, 1U));
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&sdStats));
    {
        uint32 sdBefore = sdStats.SdTx;

        info.SduDataPtr = rxPdu;
        info.SduMetaDataPtr = NULL_PTR;
        info.SduLength = 10U;
        UdpNm_RxIndication(0U, &info);
        TEST_ASSERT_EQ(1UL, UdpNm_GetPncVector(0U));
        TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&sdStats));
        TEST_ASSERT(sdStats.SdTx > sdBefore);
        TEST_ASSERT_EQ(E_OK, UdpNm_GetPduData(0U, pdu, &len));
        TEST_ASSERT_MEM(user, &pdu[2], 4U);

        sdBefore = sdStats.SdTx;
        TEST_ASSERT_EQ(E_OK, UdpNm_SetPncSdMapping(0U, 0UL, 0U, 0U));
        TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&sdStats));
        TEST_ASSERT(sdStats.SdTx > sdBefore);
    }
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRelease(0U));
    for (i = 0U; i < 201U; ++i) {
        UdpNm_MainFunction();
    }
    TEST_ASSERT((UdpNm_GetState(0U) == UDPNM_STATE_READY_SLEEP) ||
                (UdpNm_GetState(0U) == UDPNM_STATE_PREPARE_BUS_SLEEP));
}

/**
 * @brief  LinNm 主从角色、控制字节与状态机。
 */
static void test_lin_nm_master_slave(void)
{
    uint8 pdu[8];
    uint8 len = 0U;
    uint8 rxPdu[8] = { 0x04U, 0x41U, 0U, 0U, 0U, 0U, 0U, 0U };
    PduInfoType info;
    LinNm_StatisticsType stats;
    uint8 i;

    TEST_BEGIN("LinNm master/slave/PDU");

    Det_Init();
    ComM_Init();
    LinNm_Init();
    TEST_ASSERT_EQ(E_OK, LinNm_SetRole(0U, LINNM_ROLE_MASTER));
    TEST_ASSERT_EQ(LINNM_ROLE_MASTER, LinNm_GetRole(0U));
    TEST_ASSERT_EQ(E_OK, LinNm_SetNodeId(0U, 0x40U));
    TEST_ASSERT_EQ(0x40U, LinNm_GetNodeId(0U));
    TEST_ASSERT_EQ(E_OK, LinNm_NetworkRequest(0U));
    LinNm_MainFunction();
    TEST_ASSERT_EQ(LINNM_STATE_NORMAL, LinNm_GetState(0U));
    for (i = 0U; i < 10U; ++i) {
        LinNm_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, LinNm_GetPduData(0U, pdu, &len));
    TEST_ASSERT_EQ(8U, len);
    TEST_ASSERT_EQ(0x40U, pdu[1]);
    TEST_ASSERT((pdu[0] & LINNM_CTRL_NM_DATA_BIT) != 0U);
    TEST_ASSERT_EQ(E_OK, LinNm_GetStatistics(&stats));
    TEST_ASSERT(stats.TxFrames >= 1UL);

    /* 从节点不主动发送，收到主节点 ReadySleep 指示后进入休眠流程。 */
    LinNm_Init();
    TEST_ASSERT_EQ(E_OK, LinNm_SetRole(1U, LINNM_ROLE_SLAVE));
    TEST_ASSERT_EQ(E_OK, LinNm_NetworkRequest(1U));
    for (i = 0U; i < 10U; ++i) {
        LinNm_MainFunction();
    }
    TEST_ASSERT_EQ(LINNM_STATE_NORMAL, LinNm_GetState(1U));
    TEST_ASSERT_EQ(E_OK, LinNm_GetStatistics(&stats));
    TEST_ASSERT_EQ(0UL, stats.TxFrames);
    info.SduDataPtr = rxPdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 8U;
    LinNm_RxIndication(1U, &info);
    TEST_ASSERT_EQ(LINNM_STATE_READY_SLEEP, LinNm_GetState(1U));
    LinNm_MainFunction();
    TEST_ASSERT_EQ(LINNM_STATE_READY_SLEEP, LinNm_GetState(1U));
}

/**
 * @brief  J1939Nm NAME 仲裁、Cannot Claim、命令与节点监控。
 */
static void test_j1939_nm_address_claim(void)
{
    uint8 claimFrame[8] = { J1939NM_MSG_ADDRESS_CLAIM, 0x80U,
                            0U, 0U, 0U, 0U, 0U, 0x03U };
    uint8 reqFrame[8] = { J1939NM_MSG_REQUEST_ADDRESS, 0xFFU,
                          0U, 0U, 0U, 0U, 0U, 0U };
    uint8 sleepFrame[8] = { J1939NM_MSG_COMMAND_SLEEP, 0xFFU,
                            0U, 0U, 0U, 0U, 0U, 0U };
    uint8 nmFrame[8] = { J1939NM_MSG_NM, 0x90U,
                         0U, 0U, 0U, 0U, 0U, 0U };
    PduInfoType info;
    J1939Nm_StatisticsType stats;
    uint8 i;

    TEST_BEGIN("J1939Nm address claim / arbitration / node monitor");

    Det_Init();
    ComM_Init();
    J1939Nm_Init();
    TEST_ASSERT_EQ(E_OK, J1939Nm_SetName(0U, 0x000000000005ULL));
    TEST_ASSERT_EQ(0x000000000005ULL, J1939Nm_GetName(0U));
    TEST_ASSERT_EQ(E_OK, J1939Nm_SetPreferredAddress(0U, 0x80U));
    TEST_ASSERT_EQ(0x80U, J1939Nm_GetAddress(0U));
    TEST_ASSERT_EQ(E_OK, J1939Nm_StartAddressClaim(0U));
    J1939Nm_MainFunction();
    TEST_ASSERT_EQ(J1939NM_AC_CLAIMING, J1939Nm_GetAddressClaimState(0U));
    for (i = 0U; i < 11U; ++i) {
        J1939Nm_MainFunction();
    }
    TEST_ASSERT_EQ(J1939NM_AC_CLAIMED, J1939Nm_GetAddressClaimState(0U));

    /* 更低 NAME 节点声明同地址：本节点失败并换址重新声明。 */
    info.SduDataPtr = claimFrame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 8U;
    J1939Nm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(J1939NM_AC_CANNOT_CLAIM,
                   J1939Nm_GetAddressClaimState(0U));
    TEST_ASSERT(J1939Nm_GetAddress(0U) != 0x80U);
    for (i = 0U; i < 80U; ++i) {
        J1939Nm_MainFunction();
    }
    TEST_ASSERT_EQ(J1939NM_AC_CLAIMED, J1939Nm_GetAddressClaimState(0U));

    /* 请求地址报文应答；命令休眠进入休眠流程。 */
    TEST_ASSERT_EQ(E_OK, J1939Nm_GetStatistics(&stats));
    {
        uint32 beforeClaims = stats.AddressClaims;

        info.SduDataPtr = reqFrame;
        J1939Nm_RxIndication(0U, &info);
        TEST_ASSERT_EQ(E_OK, J1939Nm_GetStatistics(&stats));
        TEST_ASSERT(stats.AddressClaims > beforeClaims);
    }
    TEST_ASSERT_EQ(E_OK, J1939Nm_NetworkRequest(0U));
    J1939Nm_MainFunction();
    TEST_ASSERT_EQ(J1939NM_STATE_NORMAL, J1939Nm_GetState(0U));
    info.SduDataPtr = sleepFrame;
    J1939Nm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(J1939NM_STATE_READY_SLEEP, J1939Nm_GetState(0U));

    /* 节点 NM 监控在线与超时离线。 */
    info.SduDataPtr = nmFrame;
    J1939Nm_RxIndication(0U, &info);
    TEST_ASSERT(J1939Nm_IsNodeOnline(0U, 0x90U) == TRUE);
    for (i = 0U; i < 201U; ++i) {
        J1939Nm_MainFunction();
    }
    TEST_ASSERT(J1939Nm_IsNodeOnline(0U, 0x90U) == FALSE);
}

/**
 * @brief  J1939Rm 优先级调度、带宽限制与取消。
 */
static void test_j1939_rm_scheduling(void)
{
    uint8 data[8] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U };
    J1939Rm_StatisticsType stats;

    TEST_BEGIN("J1939Rm priority/bandwidth/cancel");

    Det_Init();
    J1939Rm_Init();
    Test_J1939RmTxCount = 0U;
    Test_J1939RmLastPgn = 0UL;
    TEST_ASSERT_EQ(E_OK, J1939Rm_SetBandwidthLimit(1U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x100UL, 6U, 0xFFU, data, 8U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x200UL, 2U, 0xFFU, data, 8U));
    J1939Rm_MainFunction();
    TEST_ASSERT_EQ(0x200UL, Test_J1939RmLastPgn);
    TEST_ASSERT_EQ(J1939RM_STATUS_SENT, J1939Rm_GetStatus(0x200UL));
    TEST_ASSERT_EQ(J1939RM_STATUS_PENDING, J1939Rm_GetStatus(0x100UL));
    J1939Rm_MainFunction();
    TEST_ASSERT_EQ(0x100UL, Test_J1939RmLastPgn);
    TEST_ASSERT_EQ(J1939RM_STATUS_SENT, J1939Rm_GetStatus(0x100UL));

    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x300UL, 4U, 0xFFU, data, 8U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Cancel(0x300UL));
    TEST_ASSERT_EQ(J1939RM_STATUS_FREE, J1939Rm_GetStatus(0x300UL));

    /* 同 PGN 重复请求应更新原槽位，不得重复发送。 */
    J1939Rm_Init();
    Test_J1939RmTxCount = 0U;
    TEST_ASSERT_EQ(E_OK, J1939Rm_SetBandwidthLimit(4U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x400UL, 6U, 0xFFU, data, 8U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x400UL, 2U, 0xFFU, data, 8U));
    J1939Rm_MainFunction();
    TEST_ASSERT_EQ(1UL, Test_J1939RmTxCount);
    TEST_ASSERT_EQ(J1939RM_STATUS_SENT, J1939Rm_GetStatus(0x400UL));

    /* 队列满时高优先级请求可抢占低优先级槽位。 */
    J1939Rm_Init();
    Test_J1939RmTxCount = 0U;
    TEST_ASSERT_EQ(E_OK, J1939Rm_SetBandwidthLimit(1U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x101UL, 6U, 0xFFU, data, 8U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x102UL, 6U, 0xFFU, data, 8U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x103UL, 6U, 0xFFU, data, 8U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x104UL, 6U, 0xFFU, data, 8U));
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0x500UL, 2U, 0xFFU, data, 8U));
    TEST_ASSERT_EQ(J1939RM_STATUS_PENDING, J1939Rm_GetStatus(0x500UL));
    TEST_ASSERT_EQ(E_OK, J1939Rm_GetStatistics(&stats));
    TEST_ASSERT(stats.Preemptions >= 1UL);
    J1939Rm_MainFunction();
    TEST_ASSERT_EQ(0x500UL, Test_J1939RmLastPgn);
}

/**
 * @brief  OsekNM 直接/环模式、令牌传递与丢失恢复。
 */
static void test_osek_nm_direct_ring(void)
{
    uint8 pdu[8];
    uint8 len = 0U;
    uint8 rxRing[8] = { 0x0FU, 0x01U, 0U, 0U, 0U, 0U, 0U, 0U };
    PduInfoType info;
    OsekNM_StatisticsType stats;
    uint8 i;

    TEST_BEGIN("OsekNM direct/ring token");

    Det_Init();
    ComM_Init();
    OsekNM_Init();
    TEST_ASSERT_EQ(E_OK, OsekNM_SetMode(0U, OSEKNM_MODE_RING));
    TEST_ASSERT_EQ(OSEKNM_MODE_RING, OsekNM_GetMode(0U));
    TEST_ASSERT_EQ(E_OK, OsekNM_SetRingConfig(0U, 0x10U, 0x0FU));
    TEST_ASSERT_EQ(0x10U, OsekNM_GetNodeId(0U));
    TEST_ASSERT_EQ(E_OK, OsekNM_NetworkRequest(0U));
    OsekNM_MainFunction();
    TEST_ASSERT_EQ(OSEKNM_STATE_NORMAL, OsekNM_GetState(0U));
    for (i = 0U; i < 25U; ++i) {
        OsekNM_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, OsekNM_GetStatistics(&stats));
    TEST_ASSERT(stats.TokenLostRecovered >= 1UL);
    TEST_ASSERT_EQ(E_OK, OsekNM_GetPduData(0U, pdu, &len));
    TEST_ASSERT_EQ(8U, len);
    TEST_ASSERT_EQ(0x10U, pdu[0]);

    info.SduDataPtr = rxRing;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 8U;
    OsekNM_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, OsekNM_SetMode(1U, OSEKNM_MODE_DIRECT));
    TEST_ASSERT_EQ(E_OK, OsekNM_NetworkRequest(1U));
    OsekNM_MainFunction();
    for (i = 0U; i < 25U; ++i) {
        OsekNM_MainFunction();
    }
    TEST_ASSERT_EQ(OSEKNM_STATE_NORMAL, OsekNM_GetState(1U));
    TEST_ASSERT_EQ(E_OK, OsekNM_GetStatistics(&stats));
    TEST_ASSERT(stats.TxFrames >= 1UL);
}

/**
 * @brief  边界场景：节点表复用、PNC 超时、短帧、重初始化、多通道 ComM、DET。
 */
static void test_nm_edge_cases_and_reinit(void)
{
    uint8 frame[10];
    uint8 shortFrame[9];
    uint8 pdu[12];
    uint8 pduLen = 0U;
    uint8 data[8] = { 0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U };
    PduInfoType info;
    ComM_ModeType mode = COMM_NO_COMMUNICATION;
    SomeIp_StatisticsType sdStats;
    J1939Nm_StatisticsType jStats;
    Det_ErrorEntryType det;
    uint8 mask = 0U;
    uint8 bitPos = 0xFFU;
    uint32 before = 0UL;
    uint32 beforeClaims;
    uint32 beforeTx;
    uint8 i;
    uint16 j;

    TEST_BEGIN("NM edge cases / short frames / reinit");

    /* PNC 重初始化不得清掉其他用户通过 ComM 设置的请求与通道映射。 */
    Det_Init();
    ComM_Init();
    TEST_ASSERT_EQ(E_OK, ComM_RequestPNC(5U));
    TEST_ASSERT_EQ(E_OK, ComM_SetPncChannelMapping(6U, 0x02U));
    TEST_ASSERT_EQ(E_OK, Pnc_Init());
    TEST_ASSERT(ComM_GetPNCStatus(5U) == TRUE);
    TEST_ASSERT_EQ(E_OK, ComM_GetPncChannelMask(6U, &mask));
    TEST_ASSERT_EQ(0x02U, mask);
    TEST_ASSERT_EQ(E_OK, Pnc_GetMappedChannels(6U, &mask, &bitPos));
    TEST_ASSERT_EQ(0x02U, mask);
    TEST_ASSERT_EQ(6U, bitPos);

    /* PNC 字节向量与 Nm 32 位数值桥接，并作用于 UdpNm 发送 PN 字节。 */
    TEST_ASSERT_EQ(E_OK, Pnc_Init());
    TEST_ASSERT_EQ(E_OK, Pnc_SetChannelMapping(0U, 0x03U, 0U));
    TEST_ASSERT_EQ(E_OK, Pnc_Request(0U));
    {
        uint32 pncValue = 0UL;

        TEST_ASSERT_EQ(E_OK, Pnc_CalcTxPnValue(0U, &pncValue));
        TEST_ASSERT_EQ(1UL, pncValue);
        TEST_ASSERT_EQ(E_OK, Pnc_Init());
        TEST_ASSERT_EQ(E_OK, Pnc_SetChannelMapping(0U, 0x02U, 3U));
        TEST_ASSERT_EQ(E_OK, Pnc_ParseRxPnValue(1U, 0x00000008UL));
        TEST_ASSERT_EQ(PNC_STATE_ACTIVE, Pnc_GetState(0U));
        TEST_ASSERT_EQ(E_OK, Pnc_Init());
    }
    Det_Init();
    ComM_Init();
    Pnc_Init();
    UdpNm_Init();
    TEST_ASSERT_EQ(E_OK, Pnc_SetChannelMapping(0U, 0x01U, 0U));
    TEST_ASSERT_EQ(E_OK, Pnc_Request(0U));
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRequest(0U));
    UdpNm_MainFunction();
    TEST_ASSERT_EQ(E_OK, UdpNm_GetPduData(0U, pdu, &pduLen));
    TEST_ASSERT_EQ(0x01U, pdu[9]);
    TEST_ASSERT_EQ(E_OK, Pnc_Init());

    /* NORMAL 中 PassiveStartUp 不得残留唤醒标志导致释放后立即回 NORMAL。 */
    Det_Init();
    ComM_Init();
    Nm_Init();
    TEST_ASSERT_EQ(E_OK, Nm_NetworkRequest(1U));
    Nm_MainFunction();
    TEST_ASSERT_EQ(NM_STATE_NORMAL, Nm_GetState(1U));
    TEST_ASSERT_EQ(E_OK, Nm_PassiveStartUp(1U));
    TEST_ASSERT_EQ(E_OK, Nm_NetworkRelease(1U));
    Nm_MainFunction();
    TEST_ASSERT_EQ(NM_STATE_READY_SLEEP, Nm_GetState(1U));
    Nm_MainFunction();
    TEST_ASSERT_EQ(NM_STATE_READY_SLEEP, Nm_GetState(1U));

    /* 通用 Nm 节点表在 8 个节点超时后必须可复用。 */
    Det_Init();
    ComM_Init();
    Nm_Init();
    (void)memset(frame, 0, sizeof(frame));
    for (i = 0U; i < 8U; ++i) {
        frame[1] = (uint8)(0x10U + i);
        info.SduDataPtr = frame;
        info.SduMetaDataPtr = NULL_PTR;
        info.SduLength = 10U;
        Nm_RxIndication(0U, &info);
    }
    for (i = 0U; i < 200U; ++i) {
        Nm_MainFunctionChannel(0U);
    }
    frame[1] = 0x99U;
    Nm_RxIndication(0U, &info);
    TEST_ASSERT(Nm_IsNodeOnline(0U, 0x99U) == TRUE);

    /* CanNm 节点表复用 + 非 CAN 通道不得驱动 LIN ComM 通道。 */
    Det_Init();
    ComM_Init();
    CanNm_Init();
    (void)memset(frame, 0, sizeof(frame));
    for (i = 0U; i < 8U; ++i) {
        frame[1] = (uint8)(0x20U + i);
        info.SduDataPtr = frame;
        info.SduLength = 8U;
        CanNm_RxIndication(0U, &info);
    }
    for (i = 0U; i < 200U; ++i) {
        CanNm_MainFunction();
    }
    frame[1] = 0x98U;
    CanNm_RxIndication(0U, &info);
    TEST_ASSERT(CanNm_IsNodeOnline(0U, 0x98U) == TRUE);
    TEST_ASSERT_EQ(E_OK, CanNm_NetworkRequest(2U));
    CanNm_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(2U, &mode));
    TEST_ASSERT_EQ(COMM_NO_COMMUNICATION, mode);

    /* J1939Nm 节点表复用。 */
    Det_Init();
    ComM_Init();
    J1939Nm_Init();
    (void)memset(frame, 0, sizeof(frame));
    frame[0] = J1939NM_MSG_NM;
    for (i = 0U; i < 8U; ++i) {
        frame[1] = (uint8)(0x30U + i);
        info.SduDataPtr = frame;
        info.SduLength = 8U;
        J1939Nm_RxIndication(0U, &info);
    }
    for (i = 0U; i < 200U; ++i) {
        J1939Nm_MainFunction();
    }
    frame[1] = 0x97U;
    J1939Nm_RxIndication(0U, &info);
    TEST_ASSERT(J1939Nm_IsNodeOnline(0U, 0x97U) == TRUE);

    /* UdpNm 短帧忽略、活动请求下 PNC 超时清理。 */
    Det_Init();
    ComM_Init();
    UdpNm_Init();
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRequest(0U));
    UdpNm_MainFunction();
    (void)memset(frame, 0, sizeof(frame));
    frame[0] = 0x02U;
    frame[1] = 0x50U;
    frame[9] = 0x01U;
    info.SduDataPtr = frame;
    info.SduLength = 10U;
    UdpNm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1UL, UdpNm_GetPncVector(0U));
    TEST_ASSERT_EQ(PNC_STATE_ACTIVE, Pnc_GetState(0U));
    (void)memset(shortFrame, 0x5A, sizeof(shortFrame));
    info.SduDataPtr = shortFrame;
    info.SduLength = 8U;
    UdpNm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1UL, UdpNm_GetPncVector(0U));
    info.SduLength = 9U;
    UdpNm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1UL, UdpNm_GetPncVector(0U));
    for (i = 0U; i < 200U; ++i) {
        UdpNm_MainFunction();
    }
    TEST_ASSERT_EQ(UDPNM_STATE_NORMAL, UdpNm_GetState(0U));
    TEST_ASSERT_EQ(0UL, UdpNm_GetPncVector(0U));
    TEST_ASSERT_EQ(E_OK, Pnc_Init());
    TEST_ASSERT_EQ(E_OK, UdpNm_GetPduData(0U, pdu, &pduLen));
    TEST_ASSERT_EQ(0x00U, pdu[9]);

    /* UdpNm 重初始化停止已 Offer 服务并释放共享 ComM 请求。 */
    Det_Init();
    ComM_Init();
    SomeIp_Init();
    UdpNm_Init();
    TEST_ASSERT_EQ(E_OK, UdpNm_SetPncSdMapping(0U, 0x01UL, 0x4444U, 1U));
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRequest(0U));
    UdpNm_MainFunction();
    (void)memset(frame, 0, sizeof(frame));
    frame[9] = 0x01U;
    info.SduDataPtr = frame;
    info.SduLength = 10U;
    UdpNm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&sdStats));
    before = sdStats.SdTx;
    UdpNm_Init();
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&sdStats));
    TEST_ASSERT(sdStats.SdTx > before);
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(3U, &mode));
    TEST_ASSERT_EQ(COMM_NO_COMMUNICATION, mode);

    /* LinNm 短帧忽略；多通道共享 ComM 时一通道休眠不得释放其它活动通道。 */
    Det_Init();
    ComM_Init();
    LinNm_Init();
    (void)memset(frame, 0, sizeof(frame));
    frame[7] = 0x01U;
    info.SduDataPtr = frame;
    info.SduLength = 8U;
    LinNm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1UL, LinNm_GetPncVector(0U));
    (void)memset(shortFrame, 0x55, 4U);
    info.SduDataPtr = shortFrame;
    info.SduLength = 4U;
    LinNm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1UL, LinNm_GetPncVector(0U));
    LinNm_Init();
    TEST_ASSERT_EQ(E_OK, LinNm_NetworkRequest(0U));
    TEST_ASSERT_EQ(E_OK, LinNm_NetworkRequest(1U));
    LinNm_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(2U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);
    TEST_ASSERT_EQ(E_OK, LinNm_NetworkRelease(0U));
    for (j = 0U; j < 400U; ++j) {
        LinNm_MainFunction();
    }
    TEST_ASSERT_EQ(LINNM_STATE_NORMAL, LinNm_GetState(1U));
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(2U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);

    /* UdpNm 双通道共享 ComM：通道 0 休眠时通道 1 仍保持请求。 */
    Det_Init();
    ComM_Init();
    UdpNm_Init();
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRequest(0U));
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRequest(1U));
    UdpNm_MainFunction();
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRelease(0U));
    for (j = 0U; j < 400U; ++j) {
        UdpNm_MainFunction();
    }
    TEST_ASSERT_EQ(UDPNM_STATE_NORMAL, UdpNm_GetState(1U));
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(3U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);

    /* J1939 短报文忽略、最大地址 Cannot Claim、请求地址回复与 ComM 时序。 */
    Det_Init();
    ComM_Init();
    J1939Nm_Init();
    TEST_ASSERT_EQ(E_OK, J1939Nm_SetName(0U, 0x000000000005ULL));
    TEST_ASSERT_EQ(E_OK, J1939Nm_SetPreferredAddress(0U, 0x80U));
    TEST_ASSERT_EQ(E_OK, J1939Nm_StartAddressClaim(0U));
    J1939Nm_MainFunction();
    for (i = 0U; i < 11U; ++i) {
        J1939Nm_MainFunction();
    }
    (void)memset(frame, 0, sizeof(frame));
    frame[0] = J1939NM_MSG_ADDRESS_CLAIM;
    frame[1] = 0x80U;
    frame[7] = 0x03U;
    info.SduDataPtr = frame;
    info.SduLength = 8U;
    J1939Nm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(J1939NM_AC_CANNOT_CLAIM,
                   J1939Nm_GetAddressClaimState(0U));
    TEST_ASSERT_EQ(0x81U, J1939Nm_GetAddress(0U));
    TEST_ASSERT_EQ(E_OK, J1939Nm_GetStatistics(&jStats));
    before = jStats.Conflicts;
    frame[0] = J1939NM_MSG_ADDRESS_CLAIM;
    frame[1] = 0x81U;
    frame[7] = 0x00U;
    info.SduDataPtr = frame;
    info.SduLength = 2U;
    J1939Nm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(0x81U, J1939Nm_GetAddress(0U));
    TEST_ASSERT_EQ(E_OK, J1939Nm_GetStatistics(&jStats));
    TEST_ASSERT_EQ(before, jStats.Conflicts);

    Det_Init();
    ComM_Init();
    J1939Nm_Init();
    TEST_ASSERT_EQ(E_OK, J1939Nm_SetName(0U, 0x000000000005ULL));
    TEST_ASSERT_EQ(E_OK, J1939Nm_SetPreferredAddress(0U, 0xFDU));
    TEST_ASSERT_EQ(E_OK, J1939Nm_StartAddressClaim(0U));
    J1939Nm_MainFunction();
    (void)memset(frame, 0, sizeof(frame));
    frame[0] = J1939NM_MSG_CANNOT_CLAIM;
    frame[1] = 0xFDU;
    info.SduDataPtr = frame;
    info.SduLength = 8U;
    J1939Nm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(J1939NM_AC_CANNOT_CLAIM,
                   J1939Nm_GetAddressClaimState(0U));
    TEST_ASSERT_EQ(J1939NM_NULL_ADDRESS, J1939Nm_GetAddress(0U));
    TEST_ASSERT_EQ(E_OK, J1939Nm_GetStatistics(&jStats));
    beforeClaims = jStats.AddressClaims;
    beforeTx = jStats.TxFrames;
    frame[0] = J1939NM_MSG_REQUEST_ADDRESS;
    frame[1] = J1939NM_NULL_ADDRESS;
    J1939Nm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, J1939Nm_GetStatistics(&jStats));
    TEST_ASSERT_EQ(beforeClaims, jStats.AddressClaims);
    TEST_ASSERT(jStats.TxFrames > beforeTx);

    Det_Init();
    ComM_Init();
    J1939Nm_Init();
    TEST_ASSERT_EQ(E_OK, J1939Nm_NetworkRequest(0U));
    J1939Nm_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);
    (void)memset(frame, 0, sizeof(frame));
    frame[0] = J1939NM_MSG_COMMAND_SLEEP;
    frame[1] = J1939NM_NULL_ADDRESS;
    info.SduDataPtr = frame;
    info.SduLength = 8U;
    J1939Nm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(J1939NM_STATE_READY_SLEEP, J1939Nm_GetState(0U));
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);
    for (i = 0U; i < 150U; ++i) {
        J1939Nm_MainFunction();
    }
    TEST_ASSERT_EQ(J1939NM_STATE_PREPARE_BUS_SLEEP, J1939Nm_GetState(0U));
    J1939Nm_MainFunction();
    TEST_ASSERT_EQ(J1939NM_STATE_READY_BUS_SLEEP, J1939Nm_GetState(0U));
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_SILENT_COMMUNICATION, mode);

    /* DET 错误码区分长度错误，PNC 通道掩码拒绝越界位。 */
    Det_Init();
    J1939Rm_Init();
    Det_Clear();
    TEST_ASSERT_EQ(E_NOT_OK, J1939Rm_Request(0x100UL, 6U, 0xFFU, data, 9U));
    TEST_ASSERT(Det_GetLastError(&det) == TRUE);
    TEST_ASSERT_EQ(BSW_MODULE_ID_J1939RM, det.ModuleId);
    TEST_ASSERT_EQ(BSW_API_TRANSMIT, det.ApiId);
    TEST_ASSERT_EQ(BSW_E_PARAM_LENGTH, det.ErrorId);
    TEST_ASSERT_EQ(E_OK, Pnc_Init());
    Det_Clear();
    TEST_ASSERT_EQ(E_NOT_OK, Pnc_SetChannelMapping(0U, 0x11U, 0U));
    TEST_ASSERT(Det_GetLastError(&det) == TRUE);
    TEST_ASSERT_EQ(BSW_MODULE_ID_PNC, det.ModuleId);
    TEST_ASSERT_EQ(BSW_E_PARAM_VALUE, det.ErrorId);
}

/**
 * @brief  网络管理栈补全测试入口。
 */
void run_nm_stack_tests(void)
{
    test_pnc_state_vector_gateway();
    test_generic_nm_state_machine();
    test_can_nm_pdu_and_states();
    test_udp_nm_pdu_timing_pnc();
    test_lin_nm_master_slave();
    test_j1939_nm_address_claim();
    test_j1939_rm_scheduling();
    test_osek_nm_direct_ring();
    test_nm_edge_cases_and_reinit();
}
