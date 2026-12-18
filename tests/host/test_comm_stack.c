/**
 * @file    test_comm_stack.c
 * @brief   BSW 通信栈补全测试（PduR/Com/ComM/Eth/TcpIp/SoAd/SomeIp/DoIP）。
 */

#include "test_framework.h"

#include <string.h>

#include "Det.h"
#include "PduR.h"
#include "Com.h"
#include "Can.h"
#include "CanIf.h"
#include "EthIf.h"
#include "Bsw_Config.h"
#include "ComM.h"
#include "IpduM.h"
#include "ComXf.h"
#include "Eth.h"
#include "EthSM.h"
#include "EthTSyn.h"
#include "TcpIp.h"
#include "SoAd.h"
#include "SomeIp.h"
#include "SomeIpNm.h"
#include "DoIP.h"
#include "Dds.h"
#include "Dcm.h"
#include "UdpNm.h"
#include "CanTp.h"
#include "LinIf.h"
#include "Lin.h"

/* 强符号覆盖 Eth 弱 HAL，用于捕获发送帧与模拟链路状态。 */
static uint8 Test_EthTxFrame[1600];
static uint16 Test_EthTxLength;
static uint32 Test_EthTxCount;
static uint8 Test_EthTxTags[16];
static boolean Test_EthLinkUp = TRUE;
static uint8 Test_EthRxPayload[1600];
static uint16 Test_EthRxLength;
static uint32 Test_EthRxCount;

Std_ReturnType Eth_Hal_Transmit(uint8 controller, const uint8 *data, uint16 len)
{
    uint16 i;

    (void)controller;
    Test_EthTxLength = len;
    if (Test_EthTxCount < 16U) {
        Test_EthTxTags[Test_EthTxCount] = (len > 14U) ? data[14] : 0U;
    }
    ++Test_EthTxCount;
    for (i = 0U; (i < len) && (i < (uint16)sizeof(Test_EthTxFrame)); ++i) {
        Test_EthTxFrame[i] = data[i];
    }
    return E_OK;
}

boolean Eth_Hal_GetLinkState(uint8 controller)
{
    (void)controller;
    return Test_EthLinkUp;
}

static uint32 Test_CanTxCount;
static uint8 Test_CanLastLength;
static uint8 Test_CanLastData[8];
static uint32 Test_LinTxCount;
static uint8 Test_LinLastId;

Can_ReturnType Can_Hal_Transmit(uint8 controller, const Can_PduType *pdu)
{
    uint8 i;

    (void)controller;
    ++Test_CanTxCount;
    Test_CanLastLength = pdu->length;
    for (i = 0U; (i < pdu->length) && (i < 8U); ++i) {
        Test_CanLastData[i] = pdu->data[i];
    }
    return CAN_OK;
}

Std_ReturnType Lin_Hal_Send(uint8 channel, uint8 id, const uint8 *data,
                            uint8 length)
{
    (void)channel;
    (void)data;
    (void)length;
    ++Test_LinTxCount;
    Test_LinLastId = id;
    return E_OK;
}

static void Test_EthIfRxHandler(PduIdType rxPduId, const PduInfoType *info)
{
    uint16 i;

    (void)rxPduId;
    Test_EthRxLength = (uint16)info->SduLength;
    for (i = 0U; (i < info->SduLength) && (i < (uint16)sizeof(Test_EthRxPayload)); ++i) {
        Test_EthRxPayload[i] = info->SduDataPtr[i];
    }
    ++Test_EthRxCount;
}

/**
 * @brief  PduR 多目标分发、路由开关与跨总线网关统计。
 */
static void test_pdur_multitarget_gateway(void)
{
    PduInfoType info;
    uint8 data[4] = { 0x11U, 0x22U, 0x33U, 0x44U };
    PduR_StatisticsType stats;

    TEST_BEGIN("PduR multi-target/gateway/routing");

    Det_Init();
    Can_Init();
    CanIf_Init();
    TEST_ASSERT_EQ(CAN_OK, Can_SetControllerMode(0U, CAN_MODE_NORMAL));
    EthIf_Init();
    PduR_Init();

    info.SduDataPtr = data;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 4U;

    /* 源 PDU 13 同时路由到 CanIf 4 与 CanIf 5。 */
    TEST_ASSERT_EQ(E_OK, PduR_Transmit(13U, &info));
    TEST_ASSERT_EQ(E_OK, PduR_GetStatistics(&stats));
    TEST_ASSERT(stats.TxRouteCount >= 2UL);

    /* 路由可针对源 PDU 独立关闭与恢复。 */
    TEST_ASSERT_EQ(E_OK, PduR_EnableRouting(13U, FALSE));
    TEST_ASSERT_EQ(E_NOT_OK, PduR_Transmit(13U, &info));
    TEST_ASSERT_EQ(E_OK, PduR_EnableRouting(13U, TRUE));
    TEST_ASSERT_EQ(E_OK, PduR_Transmit(13U, &info));

    /* 边界：BSW_CFG_PDUR_MAX_PDU-1 合法、最大值越界。 */
    TEST_ASSERT_EQ(E_OK, PduR_EnableRouting((PduIdType)(BSW_CFG_PDUR_MAX_PDU - 1U),
                                            TRUE));
    TEST_ASSERT_EQ(E_NOT_OK, PduR_EnableRouting((PduIdType)BSW_CFG_PDUR_MAX_PDU,
                                                TRUE));

    /* 网关接收：CanIf RX PDU 15 → EthIf PDU 1。 */
    PduR_CanIfRxIndication(15U, &info);
    TEST_ASSERT_EQ(E_OK, PduR_GetStatistics(&stats));
    TEST_ASSERT_EQ(1UL, stats.GwForwarded);

    Can_MainFunction_Write();
}

/**
 * @brief  PduR 通用上行路由与 TP 缓冲。
 */
static void test_pdur_rx_and_tp(void)
{
    PduInfoType info;
    uint8 data[4] = { 0x34U, 0x12U, 0x78U, 0x56U };
    PduLengthType bufferSize = 0U;
    uint16 value = 0U;

    TEST_BEGIN("PduR RX route and TP buffer");

    Det_Init();
    PduR_Init();
    Com_Init();

    info.SduDataPtr = data;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 4U;

    /* 源 PDU 4 为 CanIf→Com I-PDU 0。 */
    PduR_RxIndication(4U, &info);
    TEST_ASSERT_EQ(E_OK, Com_ReceiveSignal(0U, &value));
    TEST_ASSERT_EQ(0x1234U, value);

    TEST_ASSERT_EQ(BUFREQ_OK,
                   PduR_CanTpStartOfReception(12U, &info,
                                              (PduLengthType)4U,
                                              &bufferSize));
    TEST_ASSERT_EQ(BUFREQ_OK,
                   PduR_CanTpCopyRxData(12U, &info, &bufferSize));
    PduR_CanTpRxIndication(12U, NTFRSLT_OK);

    /* CanTp 下层句柄 1 应映射回源路由 12 并投递到 Dcm。 */
    {
        PduR_StatisticsType stats;
        uint32 beforeDelivered = 0UL;

        TEST_ASSERT_EQ(E_OK, PduR_GetStatistics(&stats));
        beforeDelivered = stats.RxDelivered;
        bufferSize = 0U;
        TEST_ASSERT_EQ(BUFREQ_OK,
                       PduR_CanTpStartOfReception(1U, &info,
                                                  (PduLengthType)4U,
                                                  &bufferSize));
        TEST_ASSERT_EQ(BUFREQ_OK,
                       PduR_CanTpCopyRxData(1U, &info, &bufferSize));
        PduR_CanTpRxIndication(1U, NTFRSLT_OK);
        TEST_ASSERT_EQ(E_OK, PduR_GetStatistics(&stats));
        TEST_ASSERT(stats.RxDelivered > beforeDelivered);
    }
}

static Com_SignalIdType Com_LastRxCallbackSignal;
static uint8 Com_RxCallbackCount;

static void Com_TestRxCallback(Com_SignalIdType signalId)
{
    Com_LastRxCallbackSignal = signalId;
    ++Com_RxCallbackCount;
}

/**
 * @brief  Com 大端/小端/非对齐位打包解包。
 */
static void test_com_pack_unpack(void)
{
    uint8 buffer[8];

    TEST_BEGIN("Com endian bit pack/unpack");

    (void)memset(buffer, 0, sizeof(buffer));
    Com_PackSignal(buffer, 0U, 16U, 0x1234UL, TRUE);
    TEST_ASSERT_EQ(0x12, buffer[0]);
    TEST_ASSERT_EQ(0x34, buffer[1]);
    TEST_ASSERT_EQ(0x1234UL, Com_UnpackSignal(buffer, 0U, 16U, TRUE));

    (void)memset(buffer, 0, sizeof(buffer));
    Com_PackSignal(buffer, 0U, 16U, 0x1234UL, FALSE);
    TEST_ASSERT_EQ(0x34, buffer[0]);
    TEST_ASSERT_EQ(0x12, buffer[1]);
    TEST_ASSERT_EQ(0x1234UL, Com_UnpackSignal(buffer, 0U, 16U, FALSE));

    (void)memset(buffer, 0, sizeof(buffer));
    Com_PackSignal(buffer, 4U, 8U, 0xABUL, FALSE);
    TEST_ASSERT_EQ(0xB0, buffer[0]);
    TEST_ASSERT_EQ(0x0A, buffer[1]);
    TEST_ASSERT_EQ(0xABUL, Com_UnpackSignal(buffer, 4U, 8U, FALSE));

    (void)memset(buffer, 0, sizeof(buffer));
    Com_PackSignal(buffer, 4U, 8U, 0xABUL, TRUE);
    TEST_ASSERT_EQ(0x0A, buffer[0]);
    TEST_ASSERT_EQ(0xB0, buffer[1]);
    TEST_ASSERT_EQ(0xABUL, Com_UnpackSignal(buffer, 4U, 8U, TRUE));
}

/**
 * @brief  Com 更新位、组控制、元数据与 Rx 回调。
 */
static void test_com_update_group_metadata(void)
{
    uint8 value = 0x5AU;
    uint8 meta[2] = { 0xA5U, 0x5AU };
    PduInfoType info;
    uint8 data[2] = { 0x34U, 0x12U };

    TEST_BEGIN("Com update bit/group/meta/callback");

    Det_Init();
    PduR_Init();
    CanIf_Init();
    Can_Init();
    TEST_ASSERT_EQ(CAN_OK, Can_SetControllerMode(0U, CAN_MODE_NORMAL));
    Com_Init();

    Com_LastRxCallbackSignal = 0xFFFFU;
    Com_RxCallbackCount = 0U;
    TEST_ASSERT_EQ(E_OK, Com_RegisterRxCallback(0U, Com_TestRxCallback));

    TEST_ASSERT_EQ(E_OK, Com_SendSignal(4U, &value));
    TEST_ASSERT(Com_GetSignalUpdateFlag(4U) == TRUE);
    Com_ResetSignalUpdateFlag(4U);
    TEST_ASSERT(Com_GetSignalUpdateFlag(4U) == FALSE);

    /* 组 0 关闭：周期/事件 I-PDU 1 不允许触发发送。 */
    TEST_ASSERT_EQ(E_OK, Com_IPduGroupControl(0U, FALSE));
    TEST_ASSERT_EQ(E_NOT_OK, Com_TriggerIPDUSend(1U));
    TEST_ASSERT_EQ(E_OK, Com_IPduGroupControl(0U, TRUE));
    TEST_ASSERT_EQ(E_OK, Com_TriggerIPDUSend(1U));

    TEST_ASSERT_EQ(E_OK, Com_TriggerIPDUSendWithMetaData(1U, meta, 2U));

    info.SduDataPtr = data;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 2U;
    Com_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1U, Com_RxCallbackCount);
    TEST_ASSERT_EQ(0U, Com_LastRxCallbackSignal);
    TEST_ASSERT_EQ(E_OK, Com_InvalidateSignal(0U));
}

/**
 * @brief  ComM 多请求方仲裁与 PNC 联动。
 */
static void test_comm_arbitration_pnc(void)
{
    ComM_ModeType mode = COMM_NO_COMMUNICATION;

    TEST_BEGIN("ComM requester arbitration and PNC");

    Det_Init();
    ComM_Init();

    TEST_ASSERT_EQ(E_OK, ComM_RequestComMode(3U, COMM_FULL_COMMUNICATION));
    ComM_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetCurrentMode(3U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);

    /* 第二个请求方请求 SILENT：仍为 FULL；释放 FULL 后降级为 SILENT。 */
    TEST_ASSERT_EQ(E_OK, ComM_RequestComModeEx(3U, 5U,
                                               COMM_SILENT_COMMUNICATION));
    TEST_ASSERT_EQ(E_OK, ComM_RequestComMode(3U, COMM_NO_COMMUNICATION));
    ComM_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(3U, &mode));
    TEST_ASSERT_EQ(COMM_SILENT_COMMUNICATION, mode);
    TEST_ASSERT_EQ(E_OK, ComM_RequestComModeEx(3U, 5U,
                                               COMM_NO_COMMUNICATION));
    ComM_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetCurrentMode(3U, &mode));
    TEST_ASSERT_EQ(COMM_NO_COMMUNICATION, mode);

    /* PNC 0 请求应唤醒映射通道 0。 */
    TEST_ASSERT_EQ(E_OK, ComM_RequestPNC(0U));
    ComM_MainFunction();
    TEST_ASSERT(ComM_GetPNCStatus(0U) == TRUE);
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);
    TEST_ASSERT_EQ(E_OK, ComM_ReleasePNC(0U));
    ComM_MainFunction();
    TEST_ASSERT(ComM_GetPNCStatus(0U) == FALSE);
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_NO_COMMUNICATION, mode);
}

/**
 * @brief  IpduM 子 PDU 复用与接收拆包。
 */
static void test_ipdum_subpdu(void)
{
    uint8 sub0[4] = { 1U, 2U, 3U, 4U };
    uint8 sub1[2] = { 5U, 6U };
    uint8 out[16];
    uint8 length = 0U;
    uint8 outSub[4];
    uint8 rxFrame[8] = { 2U, 9U, 8U, 7U, 6U, 5U, 4U, 3U };
    PduInfoType info;

    TEST_BEGIN("IpduM sub-PDU mux/demux");

    TEST_ASSERT_EQ(E_OK, IpduM_Init());
    TEST_ASSERT_EQ(E_OK, IpduM_RegisterSubPdu(0U, 0U, 0x11U, 0U, 4U));
    TEST_ASSERT_EQ(E_OK, IpduM_RegisterSubPdu(0U, 1U, 0x11U, 4U, 2U));
    TEST_ASSERT_EQ(E_OK, IpduM_SetMuxSelector(0U, 0x11U));
    TEST_ASSERT_EQ(E_OK, IpduM_WriteSubPdu(0U, 0U, sub0, 4U));
    TEST_ASSERT_EQ(E_OK, IpduM_WriteSubPdu(0U, 1U, sub1, 2U));
    TEST_ASSERT_EQ(E_OK, IpduM_ReadContainer(0U, out, &length));
    TEST_ASSERT_EQ(6U, length);
    TEST_ASSERT_MEM(sub0, out, 4U);
    TEST_ASSERT_MEM(sub1, &out[4], 2U);
    TEST_ASSERT_EQ(E_OK, IpduM_ReadSubPdu(0U, 1U, outSub, 4U, &length));
    TEST_ASSERT_EQ(2U, length);
    TEST_ASSERT_MEM(sub1, outSub, 2U);

    info.SduDataPtr = rxFrame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 8U;
    IpduM_RxIndication(0U, &info);
    TEST_ASSERT_EQ(0x02U, IpduM_GetMuxSelector(0U));
    TEST_ASSERT_EQ(E_OK, IpduM_ReadContainer(0U, out, &length));
    TEST_ASSERT_EQ(7U, length);
    TEST_ASSERT_MEM(&rxFrame[1], out, 7U);
}

/**
 * @brief  ComXf CRC 一致性与线性/枚举转换。
 */
static void test_comxf_transform(void)
{
    uint8 payload[4] = { 1U, 2U, 3U, 4U };
    uint8 pdu[32];
    uint8 out[8];
    uint16 pduLength = 0U;
    uint16 outLength = 0U;
    ComXf_LinearConfigType linear = { 2, -10, 0U };
    ComXf_EnumMapEntryType enumMap[2] = { { 0U, 10U }, { 1U, 20U } };
    sint32 phys = 0;
    sint32 raw = 0;
    uint16 mapped = 0U;

    TEST_BEGIN("ComXf CRC/linear/enum");

    TEST_ASSERT_EQ(E_OK, ComXf_Init());
    TEST_ASSERT_EQ(E_OK, ComXf_Serialize(0x1234U, payload, 4U, pdu,
                                         &pduLength));
    TEST_ASSERT_EQ(E_OK, ComXf_Deserialize(pdu, pduLength, out, sizeof(out),
                                           &outLength));
    TEST_ASSERT_EQ(4U, outLength);
    TEST_ASSERT_MEM(payload, out, 4U);

    pdu[5] ^= 0xFFU;
    TEST_ASSERT_EQ(E_NOT_OK, ComXf_Deserialize(pdu, pduLength, out,
                                               sizeof(out), &outLength));

    TEST_ASSERT_EQ(E_OK, ComXf_RawToPhysical(100, &linear, &phys));
    TEST_ASSERT_EQ(190, phys);
    TEST_ASSERT_EQ(E_OK, ComXf_PhysicalToRaw(190, &linear, &raw));
    TEST_ASSERT_EQ(100, raw);
    TEST_ASSERT_EQ(E_OK, ComXf_MapEnum(1U, enumMap, 2U, &mapped));
    TEST_ASSERT_EQ(20U, mapped);
    TEST_ASSERT_EQ(E_NOT_OK, ComXf_MapEnum(2U, enumMap, 2U, &mapped));
}

/**
 * @brief  EthIf VLAN 插入/过滤、负载上送与统计。
 */
static void test_ethif_vlan_rx_tx(void)
{
    PduInfoType info;
    uint8 payload[4] = { 0xA1U, 0xB2U, 0xC3U, 0xD4U };
    uint8 dst[6] = { 0x10U, 0x20U, 0x30U, 0x40U, 0x50U, 0x60U };
    uint8 frame[32];
    EthIf_StatisticsType stats;

    TEST_BEGIN("EthIf VLAN TX/RX and payload dispatch");

    Det_Init();
    Test_EthTxLength = 0U;
    Test_EthRxCount = 0U;
    Test_EthRxLength = 0U;
    EthIf_Init();
    TEST_ASSERT_EQ(E_OK, EthIf_SetVlanConfig(0U, TRUE, 100U));
    TEST_ASSERT_EQ(E_OK, EthIf_RegisterRxHandler(1U, Test_EthIfRxHandler));

    info.SduDataPtr = payload;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 4U;
    TEST_ASSERT_EQ(E_OK, EthIf_TransmitEx(1U, &info, dst, 100U, 3U));
    Eth_MainFunction();
    TEST_ASSERT(Test_EthTxLength == 22U);
    TEST_ASSERT_MEM(dst, Test_EthTxFrame, 6U);
    TEST_ASSERT_EQ(0x81, Test_EthTxFrame[12]);
    TEST_ASSERT_EQ(0x00, Test_EthTxFrame[13]);
    TEST_ASSERT_EQ(0x60, Test_EthTxFrame[14]); /* PCP=3, VID=100 高 4 位 */
    TEST_ASSERT_EQ(0x64, Test_EthTxFrame[15]);
    TEST_ASSERT_EQ(0x08, Test_EthTxFrame[16]);
    TEST_ASSERT_EQ(0x00, Test_EthTxFrame[17]);
    TEST_ASSERT_MEM(payload, &Test_EthTxFrame[18], 4U);

    /* 构造带 VLAN 100 的 IPv4 接收帧。 */
    frame[0] = 0xFFU;
    frame[1] = 0xFFU;
    frame[2] = 0xFFU;
    frame[3] = 0xFFU;
    frame[4] = 0xFFU;
    frame[5] = 0xFFU;
    frame[6] = 0x02U;
    frame[7] = 0x00U;
    frame[8] = 0x00U;
    frame[9] = 0x00U;
    frame[10] = 0x00U;
    frame[11] = 0x01U;
    frame[12] = 0x81U;
    frame[13] = 0x00U;
    frame[14] = 0x60U;
    frame[15] = 0x64U;
    frame[16] = 0x08U;
    frame[17] = 0x00U;
    frame[18] = payload[0];
    frame[19] = payload[1];
    frame[20] = payload[2];
    frame[21] = payload[3];
    info.SduDataPtr = frame;
    info.SduLength = 22U;
    EthIf_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1U, Test_EthRxCount);
    TEST_ASSERT_EQ(4U, Test_EthRxLength);
    TEST_ASSERT_MEM(payload, Test_EthRxPayload, 4U);

    /* VLAN 不匹配的帧被丢弃。 */
    frame[15] = 0xC8U;
    EthIf_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1U, Test_EthRxCount);
    TEST_ASSERT_EQ(E_OK, EthIf_GetStatistics(0U, &stats));
    TEST_ASSERT(stats.RxDropped >= 1UL);
}

/**
 * @brief  EthSM 控制器 ACTIVE/LINK_DOWN 切换与链路恢复。
 */
static void test_ethsm_link_state(void)
{
    EthSM_StateType netState = ETHSM_STATE_NO_COMMUNICATION;
    EthSM_ControllerStateType ctrlState = ETHSM_CTRL_OFF;
    uint8 i;

    TEST_BEGIN("EthSM link state machine");

    Test_EthLinkUp = TRUE;
    EthSM_Init();
    TEST_ASSERT_EQ(E_OK, EthSM_GetControllerState(0U, &ctrlState));
    TEST_ASSERT_EQ(ETHSM_CTRL_OFF, ctrlState);
    {
        uint8 ethMode = ETH_MODE_ACTIVE;

        TEST_ASSERT_EQ(E_OK, Eth_GetControllerMode(0U, &ethMode));
        TEST_ASSERT_EQ(ETH_MODE_DOWN, ethMode);
    }
    TEST_ASSERT_EQ(E_OK, EthSM_RequestComMode(3U, COMM_FULL_COMMUNICATION));
    for (i = 0U; i < 4U; ++i) {
        EthSM_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, EthSM_GetState(3U, &netState));
    TEST_ASSERT_EQ(ETHSM_STATE_FULL_COMMUNICATION, netState);
    TEST_ASSERT_EQ(E_OK, EthSM_GetControllerState(0U, &ctrlState));
    TEST_ASSERT_EQ(ETHSM_CTRL_ACTIVE, ctrlState);

    Test_EthLinkUp = FALSE;
    EthSM_MainFunction();
    TEST_ASSERT_EQ(E_OK, EthSM_GetControllerState(0U, &ctrlState));
    TEST_ASSERT_EQ(ETHSM_CTRL_LINK_DOWN, ctrlState);

    Test_EthLinkUp = TRUE;
    EthSM_MainFunction();
    TEST_ASSERT_EQ(E_OK, EthSM_GetControllerState(0U, &ctrlState));
    TEST_ASSERT_EQ(ETHSM_CTRL_ACTIVE, ctrlState);
}

/**
 * @brief  EthTSyn 角色、同步接收与统计。
 */
static void test_ethtsyn_role_sync(void)
{
    PduInfoType info;
    uint8 payload[20];
    uint32 seconds = 0U;
    uint32 nanos = 0U;
    EthTSyn_StatisticsType stats;
    EthTSyn_RoleType role = ETHTSYN_ROLE_SLAVE;

    TEST_BEGIN("EthTSyn role/statistics/sync");

    Det_Init();
    EthTSyn_Init();
    TEST_ASSERT_EQ(E_OK, EthTSyn_SetRole(ETHTSYN_ROLE_SLAVE));
    TEST_ASSERT_EQ(E_OK, EthTSyn_GetRole(&role));
    TEST_ASSERT_EQ(ETHTSYN_ROLE_SLAVE, role);

    /* 20 字节同步载荷：Follow_Up(0x02)，时间戳 123456s + 500ns。 */
    (void)memset(payload, 0, sizeof(payload));
    payload[0] = 0x02U;
    payload[2] = 0x00U;
    payload[3] = 0x07U;
    payload[4] = 0x00U;
    payload[5] = 0x00U;
    payload[6] = 0x00U;
    payload[7] = 0x01U;
    payload[8] = 0xE2U;
    payload[9] = 0x40U;
    payload[10] = 0x00U;
    payload[11] = 0x00U;
    payload[12] = 0x01U;
    payload[13] = 0xF4U;
    info.SduDataPtr = payload;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 20U;
    EthTSyn_RxIndication(0U, &info);
    TEST_ASSERT(EthTSyn_IsSynchronized() == TRUE);
    TEST_ASSERT_EQ(E_OK, EthTSyn_GetTime(&seconds, &nanos));
    TEST_ASSERT_EQ(123456UL, seconds);
    TEST_ASSERT_EQ(500UL, nanos);
    TEST_ASSERT_EQ(E_OK, EthTSyn_GetStatistics(&stats));
    TEST_ASSERT(stats.RxFrames >= 1UL);
}

/**
 * @brief  TcpIp UDP/ARP/静态 ARP 缓存与挂起报文发送。
 */
static void test_tcpip_udp_arp(void)
{
    TcpIp_SockIdType sockA = TCPIP_INVALID_SOCKET;
    TcpIp_SockIdType sockB = TCPIP_INVALID_SOCKET;
    TcpIp_SockAddrType addrA;
    TcpIp_SockAddrType addrB;
    TcpIp_SockAddrType dest;
    uint8 txData[5] = { 1U, 2U, 3U, 4U, 5U };
    uint8 rxData[16];
    uint16 received = 0U;
    TcpIp_SockAddrType remote;
    PduInfoType info;
    uint8 arpReply[28];
    uint8 peerMac[6] = { 0x02U, 0xAAU, 0xBBU, 0xCCU, 0xDDU, 0xEEU };
    TcpIp_StatisticsType stats;

    TEST_BEGIN("TcpIp UDP loopback and ARP resolution");

    Det_Init();
    Test_EthTxLength = 0U;
    TcpIp_Init();
    TEST_ASSERT_EQ(E_OK, TcpIp_ResetStatistics());

    /* 本机回环 UDP 收发。 */
    sockA = TcpIp_Socket(TCPIP_SOCK_UDP, TCPIP_AF_INET);
    sockB = TcpIp_Socket(TCPIP_SOCK_UDP, TCPIP_AF_INET);
    TEST_ASSERT(sockA != TCPIP_INVALID_SOCKET);
    TEST_ASSERT(sockB != TCPIP_INVALID_SOCKET);
    addrA.addr = TCPIP_LOCAL_IP;
    addrA.port = 4000U;
    addrB.addr = 0UL;
    addrB.port = 5000U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Bind(sockA, &addrA));
    TEST_ASSERT_EQ(E_OK, TcpIp_Bind(sockB, &addrB));
    dest.addr = TCPIP_LOCAL_IP;
    dest.port = 5000U;
    TEST_ASSERT_EQ(E_OK, TcpIp_SendTo(sockA, txData, 5U, &dest));
    TEST_ASSERT_EQ(E_OK, TcpIp_ReceiveFrom(sockB, rxData, sizeof(rxData),
                                            &received, &remote));
    TEST_ASSERT_EQ(5U, received);
    TEST_ASSERT_MEM(txData, rxData, 5U);
    TEST_ASSERT_EQ(TCPIP_LOCAL_IP, remote.addr);
    TEST_ASSERT_EQ(4000U, remote.port);

    /* 外部发送：无 ARP 表项时先发 ARP 请求，收到应答后补发 UDP。 */
    dest.addr = TCPIP_IPV4(192U, 168U, 1U, 20U);
    dest.port = 9U;
    Test_EthTxLength = 0U;
    TEST_ASSERT_EQ(E_OK, TcpIp_SendTo(sockA, txData, 5U, &dest));
    Eth_MainFunction();
    TEST_ASSERT(Test_EthTxLength == 42U); /* 14 以太网头 + 28 ARP */
    TEST_ASSERT_EQ(0x08, Test_EthTxFrame[12]);
    TEST_ASSERT_EQ(0x06, Test_EthTxFrame[13]);
    TEST_ASSERT_EQ(0x00, Test_EthTxFrame[20]); /* ARP opcode 请求 */
    TEST_ASSERT_EQ(0x01, Test_EthTxFrame[21]);
    TEST_ASSERT_EQ(0xC0, Test_EthTxFrame[38]); /* target IP 192.168.1.20 */
    TEST_ASSERT_EQ(0xA8, Test_EthTxFrame[39]);
    TEST_ASSERT_EQ(0x01, Test_EthTxFrame[40]);
    TEST_ASSERT_EQ(0x14, Test_EthTxFrame[41]);

    /* 注入 ARP 应答，触发挂起 IPv4 报文发送。 */
    (void)memset(arpReply, 0, sizeof(arpReply));
    arpReply[0] = 0x00U;
    arpReply[1] = 0x01U;
    arpReply[2] = 0x08U;
    arpReply[3] = 0x00U;
    arpReply[4] = 6U;
    arpReply[5] = 4U;
    arpReply[6] = 0x00U;
    arpReply[7] = 0x02U;
    (void)memcpy(&arpReply[8], peerMac, 6U);
    arpReply[14] = 192U;
    arpReply[15] = 168U;
    arpReply[16] = 1U;
    arpReply[17] = 20U;
    arpReply[18] = 0x02U;
    arpReply[19] = 0x00U;
    arpReply[20] = 0x00U;
    arpReply[21] = 0x00U;
    arpReply[22] = 0x00U;
    arpReply[23] = 0x01U;
    arpReply[24] = 192U;
    arpReply[25] = 168U;
    arpReply[26] = 1U;
    arpReply[27] = 10U;
    info.SduDataPtr = arpReply;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 28U;
    Test_EthTxLength = 0U;
    TcpIp_RxIndication(ETHIF_PDU_ARP, &info);
    Eth_MainFunction();
    TEST_ASSERT(Test_EthTxLength == 47U); /* 14 + 20 IP + 8 UDP + 5 data */
    TEST_ASSERT_MEM(peerMac, Test_EthTxFrame, 6U);
    TEST_ASSERT_EQ(0x08, Test_EthTxFrame[12]);
    TEST_ASSERT_EQ(0x00, Test_EthTxFrame[13]);
    TEST_ASSERT_EQ(0x45, Test_EthTxFrame[14]); /* IPv4 IHL=5 */
    TEST_ASSERT_EQ(17, Test_EthTxFrame[23]);
    TEST_ASSERT_EQ(0xC0, Test_EthTxFrame[26]); /* 源 IP 192.168.1.10 */
    TEST_ASSERT_EQ(0xA8, Test_EthTxFrame[27]);
    TEST_ASSERT_EQ(0x01, Test_EthTxFrame[28]);
    TEST_ASSERT_EQ(0x0A, Test_EthTxFrame[29]);
    TEST_ASSERT_EQ(0xC0, Test_EthTxFrame[30]); /* 目的 IP 192.168.1.20 */
    TEST_ASSERT_EQ(0xA8, Test_EthTxFrame[31]);
    TEST_ASSERT_EQ(0x01, Test_EthTxFrame[32]);
    TEST_ASSERT_EQ(0x14, Test_EthTxFrame[33]);

    TEST_ASSERT_EQ(E_OK, TcpIp_GetStatistics(&stats));
    TEST_ASSERT(stats.ArpRequests >= 1UL);
    TEST_ASSERT(stats.ArpReplies >= 1UL);
    TEST_ASSERT(stats.UdpTx >= 2UL);
    TEST_ASSERT(stats.UdpRx >= 1UL);

    TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(sockA));
    TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(sockB));
}

/**
 * @brief  TcpIp TCP 连接建立/数据/关闭。
 */
static void test_tcpip_tcp_loopback(void)
{
    TcpIp_SockIdType server = TCPIP_INVALID_SOCKET;
    TcpIp_SockIdType client = TCPIP_INVALID_SOCKET;
    TcpIp_SockAddrType addr;
    TcpIp_SockAddrType peer;
    uint8 txData[8] = { 0x10U, 0x20U, 0x30U, 0x40U, 0x50U, 0x60U,
                        0x70U, 0x80U };
    uint8 rxData[300];
    uint16 received = 0U;
    uint8 state = 0U;
    uint8 i;

    TEST_BEGIN("TcpIp TCP handshake/data/close");

    Det_Init();
    TcpIp_Init();

    server = TcpIp_Socket(TCPIP_SOCK_TCP, TCPIP_AF_INET);
    client = TcpIp_Socket(TCPIP_SOCK_TCP, TCPIP_AF_INET);
    TEST_ASSERT(server != TCPIP_INVALID_SOCKET);
    TEST_ASSERT(client != TCPIP_INVALID_SOCKET);

    addr.addr = TCPIP_LOCAL_IP;
    addr.port = 6000U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Bind(server, &addr));
    TEST_ASSERT_EQ(E_OK, TcpIp_TcpListen(server));
    addr.addr = TCPIP_LOCAL_IP;
    addr.port = 6001U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Bind(client, &addr));

    peer.addr = TCPIP_LOCAL_IP;
    peer.port = 6000U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Connect(client, &peer));
    for (i = 0U; i < 4U; ++i) {
        TcpIp_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, TcpIp_GetSocketState(client, &state));
    TEST_ASSERT_EQ(TCPIP_SOCKET_STATE_ESTABLISHED, state);
    TEST_ASSERT_EQ(E_OK, TcpIp_GetSocketState(server, &state));
    TEST_ASSERT_EQ(TCPIP_SOCKET_STATE_ESTABLISHED, state);

    /* 客户端发送，服务端接收。 */
    TEST_ASSERT_EQ(E_OK, TcpIp_Send(client, txData, 8U));
    for (i = 0U; i < 4U; ++i) {
        TcpIp_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, TcpIp_ReceiveFrom(server, rxData, sizeof(rxData),
                                           &received, &peer));
    TEST_ASSERT_EQ(8U, received);
    TEST_ASSERT_MEM(txData, rxData, 8U);
    TEST_ASSERT_EQ(6001U, peer.port);

    /* 服务端回发，客户端接收。 */
    txData[0] = 0xAAU;
    TEST_ASSERT_EQ(E_OK, TcpIp_Send(server, txData, 8U));
    for (i = 0U; i < 4U; ++i) {
        TcpIp_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, TcpIp_ReceiveFrom(client, rxData, sizeof(rxData),
                                           &received, &peer));
    TEST_ASSERT_EQ(8U, received);
    TEST_ASSERT_EQ(0xAAU, rxData[0]);
    TEST_ASSERT_EQ(6000U, peer.port);

    /* 队列仍有待发数据时关闭：先发送完数据再发 FIN。 */
    {
        uint8 bigData[300];
        uint16 readTotal = 0U;
        uint16 chunk = 0U;
        uint16 j;

        for (j = 0U; j < 300U; ++j) {
            bigData[j] = (uint8)(j & 0xFFU);
        }
        TEST_ASSERT_EQ(E_OK, TcpIp_TcpTransmit(client, bigData, 300U));
        TEST_ASSERT_EQ(E_OK, TcpIp_TcpClose(client));
        for (i = 0U; i < 4U; ++i) {
            TcpIp_MainFunction();
        }
        TEST_ASSERT_EQ(E_OK, TcpIp_ReceiveFrom(server, rxData,
                                               sizeof(rxData), &chunk,
                                               &peer));
        TEST_ASSERT_EQ(256U, chunk);
        TEST_ASSERT_MEM(bigData, rxData, 256U);
        readTotal = (uint16)(readTotal + chunk);
        TEST_ASSERT_EQ(E_OK, TcpIp_ReceiveFrom(server, rxData,
                                               sizeof(rxData), &chunk,
                                               &peer));
        TEST_ASSERT_EQ(44U, chunk);
        TEST_ASSERT_MEM(&bigData[256], rxData, 44U);
        readTotal = (uint16)(readTotal + chunk);
        TEST_ASSERT_EQ(300U, readTotal);
    }

    /* 主动关闭：发送 FIN；被动端进入 CLOSE_WAIT 并关闭后，主动端进入 TIME_WAIT。 */
    TEST_ASSERT_EQ(E_OK, TcpIp_TcpClose(client));
    for (i = 0U; i < 4U; ++i) {
        TcpIp_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, TcpIp_GetSocketState(server, &state));
    TEST_ASSERT_EQ(TCPIP_SOCKET_STATE_CLOSE_WAIT, state);
    TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(server));
    for (i = 0U; i < 12U; ++i) {
        TcpIp_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, TcpIp_GetSocketState(client, &state));
    TEST_ASSERT((state == TCPIP_SOCKET_STATE_CLOSED) ||
                (state == TCPIP_SOCKET_STATE_TIME_WAIT));
}

static uint8 Test_SoAdRxPayload[256];
static uint16 Test_SoAdRxLength;
static uint32 Test_SoAdRxCount;

static void Test_SoAdRxHandler(PduIdType rxPduId, const PduInfoType *info)
{
    uint16 i;

    (void)rxPduId;
    Test_SoAdRxLength = (uint16)info->SduLength;
    for (i = 0U; (i < info->SduLength) && (i < 256U); ++i) {
        Test_SoAdRxPayload[i] = info->SduDataPtr[i];
    }
    ++Test_SoAdRxCount;
}

/**
 * @brief  SoAd PDU-套接字映射、源地址过滤与 TCP 自动重连。
 */
static void test_soad_routing_filter_reconnect(void)
{
    PduInfoType info;
    uint8 data[4] = { 0xDEU, 0xADU, 0xBEU, 0xEFU };
    TcpIp_SockAddrType remote;
    TcpIp_SockAddrType allowed;
    SoAd_ConnectionStateType conn = SOAD_CONN_CLOSED;
    SoAd_StatisticsType stats;
    uint16 sockId = TCPIP_INVALID_SOCKET;
    uint8 i;

    TEST_BEGIN("SoAd mapping/filter/reconnect");

    Det_Init();
    Test_SoAdRxCount = 0U;
    Test_SoAdRxLength = 0U;
    SoAd_Init();
    TEST_ASSERT_EQ(E_OK, SoAd_GetSocketId(1U, &sockId));
    TEST_ASSERT(sockId != TCPIP_INVALID_SOCKET);
    TEST_ASSERT_EQ(E_OK, SoAd_RegisterRxHandler(1U, Test_SoAdRxHandler));

    info.SduDataPtr = data;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 4U;

    /* UDP 回环：本端 socket 1 (30500) 发往自身，源过滤不匹配时丢弃。 */
    remote.addr = TCPIP_LOCAL_IP;
    remote.port = 30500U;
    TEST_ASSERT_EQ(E_OK, SoAd_SetRemoteAddr(1U, &remote));
    allowed.addr = TCPIP_LOCAL_IP;
    allowed.port = 30501U;
    TEST_ASSERT_EQ(E_OK, SoAd_SetRemoteFilter(1U, TRUE, &allowed));
    TEST_ASSERT_EQ(E_OK, SoAd_Transmit(1U, &info));
    SoAd_MainFunction();
    TEST_ASSERT_EQ(0U, Test_SoAdRxCount);
    TEST_ASSERT_EQ(E_OK, SoAd_GetStatistics(&stats));
    TEST_ASSERT(stats.FilterDropped >= 1UL);

    /* 源地址匹配后正常上送处理器。 */
    allowed.port = 30500U;
    TEST_ASSERT_EQ(E_OK, SoAd_SetRemoteFilter(1U, TRUE, &allowed));
    TEST_ASSERT_EQ(E_OK, SoAd_Transmit(1U, &info));
    SoAd_MainFunction();
    TEST_ASSERT_EQ(1U, Test_SoAdRxCount);
    TEST_ASSERT_EQ(4U, Test_SoAdRxLength);
    TEST_ASSERT_MEM(data, Test_SoAdRxPayload, 4U);

    /* TCP 服务端 PDU 3 与自动重连客户端 PDU 10 建链。 */
    SoAd_MainFunction();
    TEST_ASSERT_EQ(E_OK, SoAd_GetConnectionState(3U, &conn));
    TEST_ASSERT_EQ(SOAD_CONN_CONNECTED, conn);
    TEST_ASSERT_EQ(E_OK, SoAd_GetConnectionState(10U, &conn));
    TEST_ASSERT_EQ(SOAD_CONN_CONNECTED, conn);

    /* 客户端断开后自动重连。 */
    TEST_ASSERT_EQ(E_OK, SoAd_CloseConnection(10U));
    for (i = 0U; i < 40U; ++i) {
        TcpIp_MainFunction();
        SoAd_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, SoAd_GetConnectionState(10U, &conn));
    TEST_ASSERT_EQ(SOAD_CONN_CONNECTED, conn);
    TEST_ASSERT_EQ(E_OK, SoAd_GetStatistics(&stats));
    TEST_ASSERT(stats.Reconnects >= 1UL);
}

static uint8 Test_SomeIpRespPayload[64];
static uint16 Test_SomeIpRespLength;
static uint32 Test_SomeIpRespCount;

static Std_ReturnType Test_SomeIpMethodHandler(
    const SomeIp_MessageHeaderType *header,
    const uint8 *requestPayload, uint16 requestLen,
    uint8 *responsePayload, uint16 responseCapacity, uint16 *responseLen)
{
    uint16 i;

    (void)header;
    if ((requestLen == 0U) || (requestLen > responseCapacity)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < requestLen; ++i) {
        responsePayload[i] = requestPayload[requestLen - 1U - i];
    }
    *responseLen = requestLen;
    return E_OK;
}

static void Test_SomeIpResponseHandler(const SomeIp_MessageHeaderType *header,
                                       const uint8 *payload, uint16 payloadLen)
{
    uint16 i;

    (void)header;
    for (i = 0U; (i < payloadLen) && (i < 64U); ++i) {
        Test_SomeIpRespPayload[i] = payload[i];
    }
    Test_SomeIpRespLength = payloadLen;
    ++Test_SomeIpRespCount;
}

static void Test_WriteBe16(uint8 *buffer, uint16 value)
{
    buffer[0] = (uint8)(value >> 8U);
    buffer[1] = (uint8)(value & 0xFFU);
}

static void Test_WriteBe24(uint8 *buffer, uint32 value)
{
    buffer[0] = (uint8)((value >> 16U) & 0xFFU);
    buffer[1] = (uint8)((value >> 8U) & 0xFFU);
    buffer[2] = (uint8)(value & 0xFFU);
}

static void Test_WriteBe32(uint8 *buffer, uint32 value)
{
    buffer[0] = (uint8)((value >> 24U) & 0xFFU);
    buffer[1] = (uint8)((value >> 16U) & 0xFFU);
    buffer[2] = (uint8)((value >> 8U) & 0xFFU);
    buffer[3] = (uint8)(value & 0xFFU);
}

/**
 * @brief  构造一个包含单 Entry + IPv4 Endpoint Option 的 SD 帧。
 */
static uint16 Test_BuildSdFrame(uint8 *frame, uint8 entryType,
                                uint16 serviceId, uint16 instanceId,
                                uint8 majorVersion, uint32 ttl,
                                uint16 eventgroupId, uint32 ipAddr,
                                uint16 port)
{
    uint8 *sd = &frame[SOMEIP_HEADER_LENGTH];
    uint8 *entry;
    uint8 *option;
    uint16 total;

    Test_WriteBe16(&frame[0], SOMEIP_SD_SERVICE_ID);
    Test_WriteBe16(&frame[2], SOMEIP_SD_METHOD_ID);
    /* payload = flags4 + entriesLen4 + entry16 + optionsLen4 + option12 */
    Test_WriteBe32(&frame[4], 8UL + 40UL);
    Test_WriteBe16(&frame[8], 0U);
    Test_WriteBe16(&frame[10], 1U);
    frame[12] = SOMEIP_PROTOCOL_VERSION;
    frame[13] = SOMEIP_INTERFACE_VERSION;
    frame[14] = SOMEIP_MSG_NOTIFICATION;
    frame[15] = SOMEIP_RET_OK;

    sd[0] = 0xC0U;
    sd[1] = 0U;
    sd[2] = 0U;
    sd[3] = 0U;
    Test_WriteBe32(&sd[4], 16UL);
    entry = &sd[8];
    entry[0] = entryType;
    entry[1] = 0U;
    entry[2] = 0U;
    entry[3] = 1U;
    Test_WriteBe16(&entry[4], serviceId);
    Test_WriteBe16(&entry[6], instanceId);
    entry[8] = majorVersion;
    Test_WriteBe24(&entry[9], ttl);
    if ((entryType == 0x06U) || (entryType == 0x07U) ||
        (entryType == 0x08U)) {
        entry[12] = 0U;
        entry[13] = 0U;
        Test_WriteBe16(&entry[14], eventgroupId);
    } else {
        Test_WriteBe32(&entry[12], 0UL);
    }
    Test_WriteBe32(&sd[24], 12UL);
    option = &sd[28];
    Test_WriteBe16(&option[0], 0x0009U);
    option[2] = 0x04U;
    option[3] = 0U;
    Test_WriteBe32(&option[4], ipAddr);
    option[8] = 0U;
    option[9] = 17U;
    Test_WriteBe16(&option[10], port);
    total = (uint16)(SOMEIP_HEADER_LENGTH + 40U);
    return total;
}

/**
 * @brief  SOME/IP RPC 请求/响应匹配、版本校验与序列化辅助。
 */
static void test_someip_rpc_version(void)
{
    SomeIp_ServiceInstanceType service;
    uint8 payload[4] = { 1U, 2U, 3U, 4U };
    uint8 frame[32];
    PduInfoType info;
    uint16 outLen = 0U;
    uint8 outPayload[8];
    uint16 outService = 0U;
    uint16 outMethod = 0U;
    uint8 serialized[8];
    SomeIp_StatisticsType stats;
    uint8 i;

    TEST_BEGIN("SomeIp RPC/version/serialization");

    Det_Init();
    Test_SomeIpRespCount = 0U;
    Test_SomeIpRespLength = 0U;
    SomeIp_Init();
    service.serviceId = 0x1234U;
    service.instanceId = 1U;
    service.majorVersion = 1U;
    service.minorVersion = 0U;
    service.isProvider = TRUE;
    TEST_ASSERT_EQ(E_OK, SomeIp_RegisterService(&service, SOMEIP_PDU_ID));
    TEST_ASSERT_EQ(E_OK, SomeIp_RegisterMethodHandler(0x1234U, 0x0001U,
                                                      Test_SomeIpMethodHandler));
    TEST_ASSERT_EQ(E_OK, SomeIp_RegisterResponseHandler(0x1234U, 0x0001U,
                                                        Test_SomeIpResponseHandler));

    TEST_ASSERT_EQ(E_OK, SomeIp_SendRequest(0x1234U, 0x0001U, payload, 4U,
                                            0x0010U, 0x0020U));
    for (i = 0U; i < 4U; ++i) {
        SomeIp_MainFunction();
    }
    TEST_ASSERT_EQ(1U, Test_SomeIpRespCount);
    TEST_ASSERT_EQ(4U, Test_SomeIpRespLength);
    TEST_ASSERT_EQ(4U, Test_SomeIpRespPayload[0]);
    TEST_ASSERT_EQ(1U, Test_SomeIpRespPayload[3]);
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&stats));
    TEST_ASSERT(stats.RequestsHandled >= 1UL);
    TEST_ASSERT(stats.ResponsesMatched >= 1UL);

    /* 错误接口版本请求 -> ERROR(WRONG_INTERFACE_VERSION)。 */
    Test_WriteBe16(&frame[0], 0x1234U);
    Test_WriteBe16(&frame[2], 0x0001U);
    Test_WriteBe32(&frame[4], 12UL);
    Test_WriteBe16(&frame[8], 0x11U);
    Test_WriteBe16(&frame[10], 0x21U);
    frame[12] = SOMEIP_PROTOCOL_VERSION;
    frame[13] = 2U;
    frame[14] = SOMEIP_MSG_REQUEST;
    frame[15] = SOMEIP_RET_OK;
    frame[16] = 1U;
    frame[17] = 2U;
    frame[18] = 3U;
    frame[19] = 4U;
    info.SduDataPtr = frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 20U;
    SomeIp_RxIndication(SOMEIP_PDU_ID, &info);
    SomeIp_MainFunction();
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&stats));
    TEST_ASSERT(stats.VersionErrors >= 1UL);
    TEST_ASSERT(stats.ErrorResponses >= 1UL);

    /* 兼容解析函数拒绝协议版本错误。 */
    (void)memset(frame, 0, sizeof(frame));
    Test_WriteBe16(&frame[0], 0x1234U);
    Test_WriteBe16(&frame[2], 0x0001U);
    Test_WriteBe32(&frame[4], 8UL);
    frame[12] = 0x02U;
    frame[13] = 1U;
    frame[14] = SOMEIP_MSG_RESPONSE;
    frame[15] = SOMEIP_RET_OK;
    TEST_ASSERT_EQ(E_NOT_OK, SomeIp_Receive(frame, 16U, &outService,
                                            &outMethod, outPayload,
                                            sizeof(outPayload), &outLen));

    /* 大端序列化辅助（含字符串容量边界）。 */
    SomeIp_SerializeUint32(serialized, 0x12345678UL);
    TEST_ASSERT_EQ(0x12U, serialized[0]);
    TEST_ASSERT_EQ(0x78U, serialized[3]);
    TEST_ASSERT_EQ(0x12345678UL, SomeIp_DeserializeUint32(serialized));
    {
        char strOut[8];
        TEST_ASSERT_EQ(E_NOT_OK,
                       SomeIp_SerializeString((uint8 *)strOut, 8U,
                                              "12345678", &outLen));
        TEST_ASSERT_EQ(E_OK,
                       SomeIp_SerializeString((uint8 *)strOut, 8U, "abc",
                                              &outLen));
        TEST_ASSERT_EQ(4U, outLen);
        TEST_ASSERT_EQ(E_NOT_OK,
                       SomeIp_SerializeString((uint8 *)strOut, 0U, "a",
                                              &outLen));
    }
}

/**
 * @brief  SOME/IP-SD Offer/Find/Subscribe 与远端服务缓存、SomeIpNm。
 */
static void test_someip_sd_and_nm(void)
{
    uint8 frame[128];
    uint16 frameLen;
    PduInfoType info;
    boolean available = FALSE;
    SomeIp_StatisticsType stats;
    ComM_ModeType mode = COMM_NO_COMMUNICATION;
    uint32 beforeSdTx;

    TEST_BEGIN("SomeIp SD/nM service discovery");

    Det_Init();
    ComM_Init();
    Test_EthTxLength = 0U;
    SomeIp_Init();
    TEST_ASSERT_EQ(E_OK, SomeIpSd_OfferService(0x1234U, 1U));
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&stats));
    TEST_ASSERT(stats.SdTx >= 1UL);
    Eth_MainFunction();
    TEST_ASSERT(Test_EthTxLength >= 90U);
    TEST_ASSERT_EQ(0x08, Test_EthTxFrame[12]);
    TEST_ASSERT_EQ(0x00, Test_EthTxFrame[13]);
    TEST_ASSERT_EQ(17, Test_EthTxFrame[23]);
    TEST_ASSERT_EQ(224, Test_EthTxFrame[30]);
    TEST_ASSERT_EQ(244, Test_EthTxFrame[31]);
    TEST_ASSERT_EQ(224, Test_EthTxFrame[32]);
    TEST_ASSERT_EQ(245, Test_EthTxFrame[33]);
    TEST_ASSERT_EQ(0x77, Test_EthTxFrame[36]); /* 30490 */
    TEST_ASSERT_EQ(0x1A, Test_EthTxFrame[37]);
    TEST_ASSERT_EQ(0xFF, Test_EthTxFrame[42]);
    TEST_ASSERT_EQ(0xFF, Test_EthTxFrame[43]);
    TEST_ASSERT_EQ(0x81, Test_EthTxFrame[44]);
    TEST_ASSERT_EQ(0x00, Test_EthTxFrame[45]);
    TEST_ASSERT_EQ(0x01, Test_EthTxFrame[66]); /* OfferService Entry */
    TEST_ASSERT_EQ(0x12, Test_EthTxFrame[70]);
    TEST_ASSERT_EQ(0x34, Test_EthTxFrame[71]);

    /* 注入远端 OfferService 并验证缓存与 SD 统计。 */
    frameLen = Test_BuildSdFrame(frame, 0x01U, 0x4321U, 1U, 1U, 10UL, 0U,
                                 TCPIP_IPV4(192U, 168U, 1U, 20U), 30500U);
    info.SduDataPtr = frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = frameLen;
    SomeIp_RxIndication(SOMEIP_SD_PDU_ID, &info);
    TEST_ASSERT_EQ(E_OK, SomeIpSd_IsServiceAvailable(0x4321U, 1U,
                                                     &available));
    TEST_ASSERT(available == TRUE);
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&stats));
    TEST_ASSERT(stats.SdRx >= 1UL);

    /* SomeIpNm 根据远端服务可用性唤醒/释放通道 2。 */
    TEST_ASSERT_EQ(E_OK, SomeIpNm_Init());
    TEST_ASSERT_EQ(E_OK, SomeIpNm_RegisterService(0x4321U, 2U));
    SomeIpNm_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(2U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);

    /* 订阅本地已 Offer 的事件组 -> 回复 SubscribeEventgroupAck。 */
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&stats));
    beforeSdTx = stats.SdTx;
    frameLen = Test_BuildSdFrame(frame, 0x06U, 0x1234U, 1U, 1U, 3UL, 7U,
                                 TCPIP_IPV4(192U, 168U, 1U, 20U), 30500U);
    info.SduLength = frameLen;
    Test_EthTxLength = 0U;
    SomeIp_RxIndication(SOMEIP_SD_PDU_ID, &info);
    Eth_MainFunction();
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&stats));
    TEST_ASSERT(stats.SdTx > beforeSdTx);
    TEST_ASSERT(Test_EthTxLength >= 90U);
    TEST_ASSERT_EQ(0x07, Test_EthTxFrame[66]); /* SubscribeEventgroupAck */
    TEST_ASSERT_EQ(0x12, Test_EthTxFrame[70]);
    TEST_ASSERT_EQ(0x34, Test_EthTxFrame[71]);

    /* StopOffer (TTL=0) 后释放通道。 */
    frameLen = Test_BuildSdFrame(frame, 0x01U, 0x4321U, 1U, 1U, 0UL, 0U,
                                 TCPIP_IPV4(192U, 168U, 1U, 20U), 30500U);
    info.SduLength = frameLen;
    SomeIp_RxIndication(SOMEIP_SD_PDU_ID, &info);
    SomeIpNm_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(2U, &mode));
    TEST_ASSERT_EQ(COMM_NO_COMMUNICATION, mode);

    /* 服务唤醒与旧应用请求方互不覆盖。 */
    frameLen = Test_BuildSdFrame(frame, 0x01U, 0x4321U, 1U, 1U, 10UL, 0U,
                                 TCPIP_IPV4(192U, 168U, 1U, 20U), 30500U);
    info.SduLength = frameLen;
    SomeIp_RxIndication(SOMEIP_SD_PDU_ID, &info);
    SomeIpNm_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_RequestComMode(2U, COMM_FULL_COMMUNICATION));
    frameLen = Test_BuildSdFrame(frame, 0x01U, 0x4321U, 1U, 1U, 0UL, 0U,
                                 TCPIP_IPV4(192U, 168U, 1U, 20U), 30500U);
    info.SduLength = frameLen;
    SomeIp_RxIndication(SOMEIP_SD_PDU_ID, &info);
    SomeIpNm_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(2U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);
    TEST_ASSERT_EQ(E_OK, ComM_RequestComMode(2U, COMM_NO_COMMUNICATION));
    ComM_MainFunction();
}

/**
 * @brief  构造 DoIP 帧。
 */
static uint16 Test_BuildDoIPFrame(uint8 *frame, uint16 payloadType,
                                  const uint8 *payload, uint16 payloadLen)
{
    uint16 i;

    frame[0] = DOIP_PROTOCOL_VERSION;
    frame[1] = DOIP_INVERSE_PROTOCOL_VERSION;
    Test_WriteBe16(&frame[2], payloadType);
    Test_WriteBe32(&frame[4], (uint32)payloadLen);
    for (i = 0U; i < payloadLen; ++i) {
        frame[8U + i] = payload[i];
    }
    return (uint16)(DOIP_HEADER_LENGTH + payloadLen);
}

/**
 * @brief  DoIP 车辆公告/UDP、路由激活、诊断透传、NACK、状态与超时、TLS 门控。
 */
static void test_doip_discovery_diag_tls(void)
{
    uint8 frame[64];
    uint8 payload[16];
    uint16 frameLen;
    PduInfoType info;
    DoIP_ConnectionStateType conn = DOIP_CONNECTION_STATE_CLOSED;
    DoIP_StatisticsType stats;
    uint32 txBefore;
    boolean tls = TRUE;

    TEST_BEGIN("DoIP discovery/diag/status/timeout/TLS");

    Det_Init();
    Dcm_Init();
    Test_EthTxLength = 0U;
    DoIP_Init();

    /* 车辆公告通过 UDP 广播发送。 */
    TEST_ASSERT_EQ(E_OK, DoIP_SendVehicleAnnouncement());
    Eth_MainFunction();
    TEST_ASSERT(Test_EthTxLength >= 80U);
    TEST_ASSERT_EQ(0x08, Test_EthTxFrame[12]);
    TEST_ASSERT_EQ(0x00, Test_EthTxFrame[13]);
    TEST_ASSERT_EQ(17, Test_EthTxFrame[23]);
    TEST_ASSERT_EQ(0xFF, Test_EthTxFrame[30]);
    TEST_ASSERT_EQ(0xFF, Test_EthTxFrame[33]);
    TEST_ASSERT_EQ(0x34, Test_EthTxFrame[36]); /* DoIP UDP 13400 */
    TEST_ASSERT_EQ(0x58, Test_EthTxFrame[37]);
    TEST_ASSERT_EQ(DOIP_PROTOCOL_VERSION, Test_EthTxFrame[42]);
    TEST_ASSERT_EQ(DOIP_INVERSE_PROTOCOL_VERSION, Test_EthTxFrame[43]);
    TEST_ASSERT_EQ(0x00, Test_EthTxFrame[44]);
    TEST_ASSERT_EQ(0x04, Test_EthTxFrame[45]); /* Vehicle Announcement */

    /* 路由激活请求 0x0005 -> 响应并建立连接。 */
    Test_WriteBe16(&payload[0], DOIP_LOGICAL_ADDRESS_TESTER);
    payload[2] = 0x00U;
    payload[3] = 0U;
    payload[4] = 0U;
    payload[5] = 0U;
    payload[6] = 0U;
    frameLen = Test_BuildDoIPFrame(frame, DOIP_PT_ROUTING_ACTIVATION_REQUEST,
                                   payload, 7U);
    info.SduDataPtr = frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = frameLen;
    DoIP_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, DoIP_GetConnectionState(0U, &conn));
    TEST_ASSERT_EQ(DOIP_CONNECTION_STATE_ACTIVE, conn);

    /* 诊断报文透传 + ACK。 */
    Test_WriteBe16(&payload[0], DOIP_LOGICAL_ADDRESS_TESTER);
    Test_WriteBe16(&payload[2], DOIP_LOGICAL_ADDRESS_ENTITY);
    payload[4] = 0x3EU;
    payload[5] = 0x00U;
    frameLen = Test_BuildDoIPFrame(frame, DOIP_PT_DIAGNOSTIC_MESSAGE,
                                   payload, 6U);
    info.SduLength = frameLen;
    DoIP_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&stats));
    TEST_ASSERT(stats.DiagnosticMessages >= 1UL);
    TEST_ASSERT(stats.Acks >= 1UL);

    /* 非法目标地址 -> NACK。 */
    Test_WriteBe16(&payload[0], DOIP_LOGICAL_ADDRESS_TESTER);
    Test_WriteBe16(&payload[2], 0x1234U);
    frameLen = Test_BuildDoIPFrame(frame, DOIP_PT_DIAGNOSTIC_MESSAGE,
                                   payload, 6U);
    info.SduLength = frameLen;
    DoIP_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&stats));
    TEST_ASSERT(stats.Nacks >= 1UL);

    /* Alive check / Entity status / Power mode 请求均有响应。 */
    txBefore = stats.TxFrames;
    info.SduDataPtr = frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = Test_BuildDoIPFrame(frame, DOIP_PT_ALIVE_CHECK_REQUEST,
                                         payload, 0U);
    DoIP_RxIndication(0U, &info);
    info.SduLength = Test_BuildDoIPFrame(frame, DOIP_PT_ENTITY_STATUS_REQUEST,
                                         payload, 0U);
    DoIP_RxIndication(0U, &info);
    info.SduLength = Test_BuildDoIPFrame(frame,
                                         DOIP_PT_POWER_MODE_INFO_REQUEST,
                                         payload, 0U);
    DoIP_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&stats));
    TEST_ASSERT(stats.TxFrames >= (txBefore + 3UL));

    /* 连接无活动超时关闭。 */
    TEST_ASSERT_EQ(E_OK, DoIP_SetInactivityTimeout(2UL));
    DoIP_MainFunction();
    DoIP_MainFunction();
    DoIP_MainFunction();
    TEST_ASSERT_EQ(E_OK, DoIP_GetConnectionState(0U, &conn));
    TEST_ASSERT_EQ(DOIP_CONNECTION_STATE_CLOSED, conn);

    /* TLS 默认门控关闭。 */
    TEST_ASSERT_EQ(E_NOT_OK, DoIP_EnableTls(TRUE));
    TEST_ASSERT_EQ(E_OK, DoIP_GetTlsEnabled(&tls));
    TEST_ASSERT(tls == FALSE);
}

static uint8 Test_DdsLastTopic;
static uint8 Test_DdsCallbackData[16];
static uint16 Test_DdsCallbackLength;
static uint32 Test_DdsCallbackCount;

static void Test_DdsCallback(const uint8 *data, uint16 len)
{
    uint8 i;

    Test_DdsLastTopic = 1U;
    Test_DdsCallbackLength = len;
    for (i = 0U; (i < len) && (i < 16U); ++i) {
        Test_DdsCallbackData[i] = data[i];
    }
    ++Test_DdsCallbackCount;
}

/**
 * @brief  DDS QoS/DataWriter/DataReader/历史样本与 RTPS 序列化。
 */
static void test_dds_qos_rtps(void)
{
    Dds_QosType qos;
    Dds_EntityIdType writer = 0U;
    Dds_EntityIdType reader = 0U;
    uint8 sample1[4] = { 1U, 2U, 3U, 4U };
    uint8 sample2[4] = { 5U, 6U, 7U, 8U };
    uint8 out[8];
    uint16 outLen = 0U;
    uint32 seq = 0U;
    uint8 rtps[64];
    uint16 written = 0U;
    uint8 prefix[12] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U };
    Dds_StatisticsType stats;

    TEST_BEGIN("DDS QoS/history/RTPS");

    Det_Init();
    Dds_Init();
    qos.reliability = DDS_RELIABILITY_RELIABLE;
    qos.historyDepth = 2U;
    qos.deadlineMs = 100U;
    qos.livelinessLeaseMs = 500U;
    qos.durable = FALSE;

    TEST_ASSERT_EQ(E_OK, Dds_RegisterTopic(0U, "VehicleSpeed", &qos));
    TEST_ASSERT_EQ(E_OK, Dds_CreateDataWriter(0U, &qos, &writer));
    TEST_ASSERT_EQ(E_OK, Dds_CreateDataReader(0U, &qos, &reader));
    TEST_ASSERT_EQ(E_OK, Dds_Write(writer, sample1, 4U));
    TEST_ASSERT_EQ(E_OK, Dds_Write(writer, sample2, 4U));
    TEST_ASSERT_EQ(E_OK, Dds_MainFunction());
    TEST_ASSERT_EQ(E_OK, Dds_Take(reader, out, sizeof(out), &outLen, &seq));
    TEST_ASSERT_EQ(4U, outLen);
    TEST_ASSERT_EQ(1UL, seq);
    TEST_ASSERT_MEM(sample1, out, 4U);
    TEST_ASSERT_EQ(E_OK, Dds_Take(reader, out, sizeof(out), &outLen, &seq));
    TEST_ASSERT_MEM(sample2, out, 4U);
    TEST_ASSERT_EQ(E_NOT_OK, Dds_Take(reader, out, sizeof(out), &outLen, &seq));

    /* 兼容旧回调订阅接口。 */
    Test_DdsCallbackCount = 0U;
    TEST_ASSERT_EQ(E_OK, Dds_Subscribe(1U, Test_DdsCallback));
    TEST_ASSERT_EQ(E_OK, Dds_Publish(1U, sample1, 4U));
    TEST_ASSERT_EQ(E_OK, Dds_MainFunction());
    TEST_ASSERT_EQ(1U, Test_DdsCallbackCount);
    TEST_ASSERT_EQ(4U, Test_DdsCallbackLength);

    /* RTPS 头与 DATA 子报文序列化。 */
    TEST_ASSERT_EQ(E_OK, Dds_SerializeRtpsHeader(rtps, sizeof(rtps), prefix));
    TEST_ASSERT_MEM("RTPS", rtps, 4U);
    TEST_ASSERT_EQ(2U, rtps[4]);
    TEST_ASSERT_EQ(3U, rtps[5]);
    TEST_ASSERT_MEM(prefix, &rtps[8], 12U);
    TEST_ASSERT_EQ(E_OK, Dds_SerializeRtpsData(rtps, sizeof(rtps), &written,
                                               0x03U, 0x04U, 7UL, sample1, 4U));
    TEST_ASSERT(written > 28U);
    TEST_ASSERT_MEM("RTPS", rtps, 4U);
    TEST_ASSERT_EQ(0x15U, rtps[20]); /* DATA submessage id */
    TEST_ASSERT_EQ(E_OK, Dds_GetStatistics(&stats));
    TEST_ASSERT(stats.PublishedSamples >= 3UL);
    TEST_ASSERT_EQ(E_NOT_OK, Dds_SerializeRtpsData(rtps, 12U, &written,
                                                   0x03U, 0x04U, 8UL,
                                                   sample1, 65500U));
}

/**
 * @brief  TcpIp 旧版 OpenSocket/Send/Receive 回环兼容接口。
 */
static void test_tcpip_legacy_loopback(void)
{
    uint16 sock = 0U;
    uint8 txData[4] = { 9U, 8U, 7U, 6U };
    uint8 rxData[8];
    uint16 received = 0U;

    TEST_BEGIN("TcpIp legacy OpenSocket loopback");

    Det_Init();
    TcpIp_Init();
    TEST_ASSERT_EQ(E_OK, TcpIp_OpenSocket(&sock, TCPIP_PROTOCOL_UDP, 12345U));
    TEST_ASSERT_EQ(E_OK, TcpIp_Send(sock, txData, 4U));
    TcpIp_MainFunction();
    TEST_ASSERT_EQ(E_OK, TcpIp_Receive(sock, rxData, sizeof(rxData),
                                       &received));
    TEST_ASSERT_EQ(4U, received);
    TEST_ASSERT_MEM(txData, rxData, 4U);
    TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(sock));
}

/**
 * @brief  Eth 驱动多优先级与发送环空洞顺序。
 */
static void test_eth_priority_ring(void)
{
    uint8 frame[60];
    uint8 priorities[6] = { 1U, 1U, 7U, 3U, 0U, 5U };
    uint8 tags[6] = { 11U, 12U, 17U, 13U, 10U, 15U };
    uint8 i;

    TEST_BEGIN("Eth priority TX ring ordering");

    Det_Init();
    Eth_Init();
    Test_EthTxCount = 0U;
    for (i = 0U; i < 6U; ++i) {
        uint8 j;

        for (j = 0U; j < 60U; ++j) {
            frame[j] = 0U;
        }
        frame[14] = tags[i];
        TEST_ASSERT_EQ(E_OK, Eth_TransmitWithPriority(0U, priorities[i],
                                                      frame, 60U));
    }
    Eth_MainFunction();
    TEST_ASSERT_EQ(4U, Test_EthTxCount);
    TEST_ASSERT_EQ(17U, Test_EthTxTags[0]);
    TEST_ASSERT_EQ(15U, Test_EthTxTags[1]);
    TEST_ASSERT_EQ(13U, Test_EthTxTags[2]);
    TEST_ASSERT_EQ(11U, Test_EthTxTags[3]);
    Eth_MainFunction();
    TEST_ASSERT_EQ(6U, Test_EthTxCount);
    TEST_ASSERT_EQ(12U, Test_EthTxTags[4]);
    TEST_ASSERT_EQ(10U, Test_EthTxTags[5]);
}

/**
 * @brief  UdpNm PDU 接收、PNC 过滤与 ComM PNC 联动。
 */
static void test_udpnm_pnc_comm(void)
{
    PduInfoType info;
    uint8 nmPdu[10] = { 0x02U, 0x50U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0x01U };
    uint8 nmZero[10] = { 0x00U, 0x50U, 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0x00U };
    ComM_ModeType mode = COMM_NO_COMMUNICATION;

    TEST_BEGIN("UdpNm PNC -> ComM partial wake");

    Det_Init();
    ComM_Init();
    UdpNm_Init();
    TEST_ASSERT_EQ(E_OK, ComM_SetPncChannelMapping(0U, 0x01U));
    TEST_ASSERT_EQ(E_OK, UdpNm_SetPncFilterMask(0U, 0x000000FFUL));
    info.SduDataPtr = nmPdu;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 10U;
    UdpNm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(1UL, UdpNm_GetPncVector(0U));
    UdpNm_MainFunction();
    ComM_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, mode);

    info.SduDataPtr = nmZero;
    UdpNm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(0UL, UdpNm_GetPncVector(0U));
    UdpNm_MainFunction();
    ComM_MainFunction();
    TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
    TEST_ASSERT_EQ(COMM_NO_COMMUNICATION, mode);

    /* PNC 超时后清除位向量并释放通道，短帧不得复用旧字节。 */
    {
        uint8 i;

        info.SduDataPtr = nmPdu;
        UdpNm_RxIndication(0U, &info);
        UdpNm_MainFunction();
        TEST_ASSERT_EQ(1UL, UdpNm_GetPncVector(0U));
        for (i = 0U; i < 205U; ++i) {
            UdpNm_MainFunction();
        }
        TEST_ASSERT_EQ(0UL, UdpNm_GetPncVector(0U));
        ComM_MainFunction();
        TEST_ASSERT_EQ(E_OK, ComM_GetRequestedMode(0U, &mode));
        TEST_ASSERT_EQ(COMM_NO_COMMUNICATION, mode);
        info.SduDataPtr = nmPdu;
        info.SduLength = 4U;
        UdpNm_RxIndication(0U, &info);
        TEST_ASSERT_EQ(0UL, UdpNm_GetPncVector(0U));
    }
}

/**
 * @brief  CanTp 多帧流控与 CanIf 取消发送。
 */
static void test_cantp_flow_canif_cancel(void)
{
    uint8 payload[15] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U,
                          11U, 12U, 13U, 14U, 15U };
    uint8 fcWait[3] = { 0x31U, 0x00U, 0x00U };
    uint8 fc[3] = { 0x30U, 0x00U, 0x00U };
    PduInfoType info;
    PduInfoType fcInfo;

    TEST_BEGIN("CanTp flow control and CanIf cancel");

    Det_Init();
    Can_Init();
    CanIf_Init();
    PduR_Init();
    CanTp_Init();
    TEST_ASSERT_EQ(CAN_OK, Can_SetControllerMode(0U, CAN_MODE_NORMAL));
    Test_CanTxCount = 0U;

    info.SduDataPtr = payload;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 15U;
    TEST_ASSERT_EQ(E_OK, CanTp_Transmit(0U, &info));
    Can_MainFunction_Write();
    TEST_ASSERT_EQ(1U, Test_CanTxCount);
    TEST_ASSERT_EQ(8U, Test_CanLastLength);
    TEST_ASSERT_EQ(0x10U, Test_CanLastData[0]);
    TEST_ASSERT_EQ(0x0FU, Test_CanLastData[1]);

    /* 等待 FC：WAIT 与未收到 CTS 前不得发送 CF。 */
    CanTp_MainFunction();
    Can_MainFunction_Write();
    TEST_ASSERT_EQ(1U, Test_CanTxCount);
    fcInfo.SduDataPtr = fcWait;
    fcInfo.SduMetaDataPtr = NULL_PTR;
    fcInfo.SduLength = 3U;
    CanTp_RxIndication(0U, &fcInfo);
    CanTp_MainFunction();
    Can_MainFunction_Write();
    TEST_ASSERT_EQ(1U, Test_CanTxCount);

    fcInfo.SduDataPtr = fc;
    fcInfo.SduMetaDataPtr = NULL_PTR;
    fcInfo.SduLength = 3U;
    CanTp_RxIndication(0U, &fcInfo);
    CanTp_MainFunction();
    Can_MainFunction_Write();
    TEST_ASSERT_EQ(2U, Test_CanTxCount);
    TEST_ASSERT_EQ(0x21U, Test_CanLastData[0]);
    TEST_ASSERT_EQ(7U, Test_CanLastData[1]);
    CanTp_MainFunction();
    Can_MainFunction_Write();
    TEST_ASSERT_EQ(3U, Test_CanTxCount);
    TEST_ASSERT_EQ(0x22U, Test_CanLastData[0]);
    TEST_ASSERT_EQ(15U, Test_CanLastData[2]);
    CanTp_MainFunction();

    /* 最后一帧恰好填满块且发送完成：不得等待下一个 FC。 */
    {
        uint8 payload13[13] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U,
                                10U, 11U, 12U, 13U };
        uint8 fc1[3] = { 0x30U, 0x01U, 0x00U };
        PduInfoType info13;

        info13.SduDataPtr = payload13;
        info13.SduMetaDataPtr = NULL_PTR;
        info13.SduLength = 13U;
        TEST_ASSERT_EQ(E_OK, CanTp_Transmit(0U, &info13));
        Can_MainFunction_Write();
        fcInfo.SduDataPtr = fc1;
        fcInfo.SduLength = 3U;
        CanTp_RxIndication(0U, &fcInfo);
        CanTp_MainFunction();
        Can_MainFunction_Write();
        CanTp_MainFunction();
        TEST_ASSERT_EQ(E_OK, CanTp_Transmit(0U, &info13));
        Can_MainFunction_Write();
        CanTp_MainFunction();
    }

    /* CanIf 取消发送：取消后不进入 Can 驱动发送。 */
    Test_CanTxCount = 0U;
    info.SduLength = 8U;
    TEST_ASSERT_EQ(E_OK, CanIf_Transmit(3U, &info));
    TEST_ASSERT_EQ(E_OK, CanIf_CancelTx(3U));
    Can_MainFunction_Write();
    TEST_ASSERT_EQ(0U, Test_CanTxCount);
}

/**
 * @brief  LinIf 调度表发送。
 */
static void test_linif_schedule(void)
{
    uint8 ids[2] = { 0x10U, 0x11U };

    TEST_BEGIN("LinIf schedule table");

    Det_Init();
    Lin_Init();
    LinIf_Init();
    Test_LinTxCount = 0U;
    TEST_ASSERT_EQ(E_OK, LinIf_SetScheduleTable(0U, ids, 2U, 10U));
    TEST_ASSERT_EQ(E_OK, LinIf_SetScheduleTableActive(0U, TRUE));
    LinIf_MainFunction();
    Lin_MainFunction();
    TEST_ASSERT(Test_LinTxCount >= 1U);
    TEST_ASSERT_EQ(0x10U, Test_LinLastId);
    LinIf_MainFunction();
    Lin_MainFunction();
    TEST_ASSERT_EQ(0x11U, Test_LinLastId);
    TEST_ASSERT_EQ(E_OK, LinIf_SetScheduleTableActive(0U, FALSE));
}

/**
 * @brief  通信栈补全测试入口。
 */
void run_comm_stack_tests(void)
{
    test_pdur_multitarget_gateway();
    test_pdur_rx_and_tp();
    test_com_pack_unpack();
    test_com_update_group_metadata();
    test_comm_arbitration_pnc();
    test_ipdum_subpdu();
    test_comxf_transform();
    test_ethif_vlan_rx_tx();
    test_ethsm_link_state();
    test_ethtsyn_role_sync();
    test_tcpip_udp_arp();
    test_tcpip_tcp_loopback();
    test_soad_routing_filter_reconnect();
    test_someip_rpc_version();
    test_someip_sd_and_nm();
    test_doip_discovery_diag_tls();
    test_dds_qos_rtps();
    test_tcpip_legacy_loopback();
    test_eth_priority_ring();
    test_udpnm_pnc_comm();
    test_cantp_flow_canif_cancel();
    test_linif_schedule();
}
