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
 * @brief  通信栈补全测试入口。
 */
void run_comm_stack_tests(void)
{
    test_pdur_multitarget_gateway();
    test_pdur_rx_and_tp();
    test_com_pack_unpack();
    test_com_update_group_metadata();
}
