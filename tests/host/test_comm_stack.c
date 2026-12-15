/**
 * @file    test_comm_stack.c
 * @brief   BSW 通信栈补全测试（PduR/Com/ComM/Eth/TcpIp/SoAd/SomeIp/DoIP）。
 */

#include "test_framework.h"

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

/**
 * @brief  通信栈补全测试入口。
 */
void run_comm_stack_tests(void)
{
    test_pdur_multitarget_gateway();
    test_pdur_rx_and_tp();
}
