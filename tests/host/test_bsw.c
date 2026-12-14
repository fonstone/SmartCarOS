/**
 * @file    test_bsw.c
 * @brief   BSW 核心链路主机测试（Det/Com/PduR/Can/ComXf/IpduM/MCAL）。
 */

#include "test_framework.h"

#include "Det.h"
#include "Com.h"
#include "PduR.h"
#include "ComXf.h"
#include "IpduM.h"
#include "Can.h"
#include "CanIf.h"
#include "Dio.h"
#include "Gpt.h"
#include "Adc.h"
#include "Spi.h"
#include "StbM.h"
#include "Tm.h"
#include "WdgM.h"
#include "Dcm.h"
#include "Dem.h"
#include "NvM.h"
#include "Fee.h"
#include "Ea.h"
#include "MemIf.h"
#include "Vbl.h"
#include "Scm.h"
#include "Crypto.h"
#include "KeyM.h"
#include "E2E.h"
#include "UdpNm.h"
#include "J1939Rm.h"

/**
 * @brief  Det 错误记录与计数。
 */
static void test_det(void)
{
    Det_ErrorEntryType entry;

    TEST_BEGIN("Det report/last error");

    Det_Init();
    Det_Start();
    Det_Clear();

    TEST_ASSERT_EQ(E_OK, Det_ReportError(BSW_MODULE_ID_COM, 0U, 1U, 2U));
    TEST_ASSERT_EQ(1, Det_GetErrorCount());
    TEST_ASSERT(Det_GetLastError(&entry) == TRUE);
    TEST_ASSERT_EQ(BSW_MODULE_ID_COM, entry.ModuleId);
    TEST_ASSERT_EQ(1, entry.ApiId);
    TEST_ASSERT_EQ(2, entry.ErrorId);

    TEST_ASSERT_EQ(E_NOT_OK, Det_ReportError(0U, 0U, 0U, 0U));
}

/**
 * @brief  Com 位打包与接收路径。
 */
static void test_com_rx(void)
{
    PduInfoType info;
    uint8 data[8] = { 0x34U, 0x12U, 0x78U, 0x56U, 0xBCU, 0x9AU, 0xF0U, 0xDEU };
    uint16 value = 0U;

    TEST_BEGIN("Com RX bit unpacking");

    Det_Init();
    PduR_Init();
    CanIf_Init();
    Com_Init();

    info.SduDataPtr = data;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 8U;

    /* PDU 4 → Com I-PDU 0。 */
    CanIf_RxIndication(16U, &info);

    TEST_ASSERT_EQ(E_OK, Com_ReceiveSignal(0U, &value));
    TEST_ASSERT_EQ(0x1234, value);
    TEST_ASSERT_EQ(E_OK, Com_ReceiveSignal(1U, &value));
    TEST_ASSERT_EQ(0x5678, value);
    TEST_ASSERT_EQ(E_OK, Com_ReceiveSignal(2U, &value));
    TEST_ASSERT_EQ(0x9ABC, value);
}

/**
 * @brief  Com TX → PduR → CanIf → Can 全链路。
 */
static void test_com_tx_chain(void)
{
    uint8 signal = 0x5AU;

    TEST_BEGIN("Com TX chain to CAN driver");

    Com_Init();
    PduR_Init();
    CanIf_Init();
    Can_Init();
    TEST_ASSERT_EQ(CAN_OK, Can_SetControllerMode(0U, CAN_MODE_NORMAL));

    /* 信号 4 属于事件型 I-PDU 1，立即触发发送。 */
    TEST_ASSERT_EQ(E_OK, Com_SendSignal(4U, &signal));
    Can_MainFunction_Write();

    /* 周期 I-PDU 0 也应能发送。 */
    TEST_ASSERT_EQ(E_OK, Com_TriggerIPDUSend(0U));
    Can_MainFunction_Write();
}

/**
 * @brief  ComXf 序列化/反序列化与 CRC 拒绝。
 */
static void test_comxf(void)
{
    uint8 payload[4] = { 1U, 2U, 3U, 4U };
    uint8 pdu[32];
    uint8 out[8];
    uint16 pduLength = 0U;
    uint16 outLength = 0U;

    TEST_BEGIN("ComXf serialize/deserialize");

    TEST_ASSERT_EQ(E_OK, ComXf_Init());
    TEST_ASSERT_EQ(E_OK, ComXf_Serialize(0x1234U, payload, 4U, pdu, &pduLength));
    TEST_ASSERT_EQ(9, pduLength);
    TEST_ASSERT_EQ(0x12, pdu[0]);
    TEST_ASSERT_EQ(0x34, pdu[1]);

    TEST_ASSERT_EQ(E_OK, ComXf_Deserialize(pdu, pduLength, out, sizeof(out),
                                           &outLength));
    TEST_ASSERT_EQ(4, outLength);
    TEST_ASSERT_MEM(payload, out, 4U);

    pdu[5] ^= 0xFFU;
    TEST_ASSERT_EQ(E_NOT_OK, ComXf_Deserialize(pdu, pduLength, out, sizeof(out),
                                               &outLength));
}

/**
 * @brief  IpduM 容器读写与选择子。
 */
static void test_ipdum(void)
{
    uint8 in[4] = { 9U, 8U, 7U, 6U };
    uint8 out[8];
    uint8 length = 0U;

    TEST_BEGIN("IpduM container mux");

    TEST_ASSERT_EQ(E_OK, IpduM_Init());
    TEST_ASSERT_EQ(E_OK, IpduM_SetMuxSelector(0U, 3U));
    TEST_ASSERT_EQ(E_OK, IpduM_WriteContainer(0U, in, 4U));
    TEST_ASSERT_EQ(E_OK, IpduM_ReadContainer(0U, out, &length));
    TEST_ASSERT_EQ(4, length);
    TEST_ASSERT_MEM(in, out, 4U);
}

/**
 * @brief  MCAL 基本读写。
 */
static void test_mcal(void)
{
    uint16 adcBuffer[8];
    uint8 spiTx[8] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U };
    uint8 spiRx[8];
    uint8 i;

    TEST_BEGIN("MCAL Dio/Gpt/Adc/Spi");

    Dio_Init();
    Dio_WriteChannel(0U, DIO_LEVEL_HIGH);
    TEST_ASSERT_EQ(DIO_LEVEL_HIGH, Dio_ReadChannel(0U));
    Dio_WriteChannel(0U, DIO_LEVEL_LOW);
    TEST_ASSERT_EQ(DIO_LEVEL_LOW, Dio_ReadChannel(0U));

    Gpt_Init();
    Gpt_StartTimer(0U, 10U);
    (void)Gpt_GetTimeElapsed(0U);
    Gpt_StopTimer(0U);

    Adc_Init();
    TEST_ASSERT_EQ(E_OK, Adc_SetupResultBuffer(0U, adcBuffer));
    Adc_StartGroupConversion(0U);
    TEST_ASSERT_EQ(ADC_COMPLETED, Adc_GetGroupStatus(0U));
    TEST_ASSERT_EQ(E_OK, Adc_ReadGroup(0U, adcBuffer));

    Spi_Init();
    TEST_ASSERT_EQ(E_OK, Spi_WriteIB(0U, spiTx));
    TEST_ASSERT_EQ(E_OK, Spi_SyncTransmit(0U));
    TEST_ASSERT_EQ(E_OK, Spi_ReadIB(0U, spiRx));
    for (i = 0U; i < 8U; ++i) {
        TEST_ASSERT_EQ(spiTx[i], spiRx[i]);
    }
}

/**
 * @brief  StbM/Tm 时间推进。
 */
static void test_time(void)
{
    StbM_TimeStampType stamp;
    StbM_TimeBaseStatusType status;
    Tm_TimeType before;
    Tm_TimeType after;

    TEST_BEGIN("StbM/Tm time advance");

    StbM_Init();
    TEST_ASSERT_EQ(E_OK, StbM_GetCurrentTime(0U, &stamp, &status));
    TEST_ASSERT_EQ(0, stamp.seconds);
    StbM_MainFunction();
    TEST_ASSERT_EQ(E_OK, StbM_GetCurrentTime(0U, &stamp, &status));
    TEST_ASSERT(stamp.nanoseconds >= 1000000UL);

    Tm_Init();
    before = Tm_GetTime();
    after = Tm_Hal_GetCounterUs();
    TEST_ASSERT(after >= before);
}

/**
 * @brief  WdgM 检查点与状态。
 */
static void test_wdgm(void)
{
    WdgM_LocalStatusType status;

    TEST_BEGIN("WdgM checkpoint supervision");

    WdgM_Init();
    TEST_ASSERT_EQ(E_OK, WdgM_CheckpointReached(0U, 1U));
    TEST_ASSERT_EQ(E_OK, WdgM_GetLocalStatus(0U, &status));
    TEST_ASSERT_EQ(WDGM_LOCAL_STATUS_OK, status);
    TEST_ASSERT_EQ(E_NOT_OK, WdgM_CheckpointReached(0U, 0U));
}

/**
 * @brief  Dem 去抖与 DTC 状态。
 */
static void test_dem(void)
{
    uint8 status = 0U;
    uint32 dtc = 0U;
    uint8 i;

    TEST_BEGIN("Dem debounce/confirmed DTC");

    Dem_Init();
    for (i = 0U; i < 5U; ++i) {
        (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_FAILED);
    }

    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(0U, &status));
    TEST_ASSERT((status & 0x08U) != 0U);

    TEST_ASSERT_EQ(E_OK, Dem_GetDTCByIndex(0U, &dtc, &status));
    TEST_ASSERT_EQ(E_OK, Dem_ClearDTC(dtc));
}

/**
 * @brief  NvM 写读回环（Fee 设备）。
 */
static void test_nvm(void)
{
    uint8 written[8] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U };
    uint8 readBack[8];
    uint8 i;

    TEST_BEGIN("NvM write/read round-trip");

    Fee_Init();
    Ea_Init();
    MemIf_Init();
    NvM_Init();

    for (i = 0U; i < 8U; ++i) {
        readBack[i] = 0U;
    }

    TEST_ASSERT_EQ(E_OK, NvM_WriteBlock(1U, written));
    for (i = 0U; i < 20U; ++i) {
        NvM_MainFunction();
    }

    TEST_ASSERT_EQ(E_OK, NvM_ReadBlock(1U, readBack));
    for (i = 0U; i < 20U; ++i) {
        NvM_MainFunction();
    }

    TEST_ASSERT_MEM(written, readBack, 8U);
}

/**
 * @brief  Vbl 初始状态与 OTA 参数校验。
 */
static void test_vbl(void)
{
    TEST_BEGIN("Vbl initial validity");

    Vbl_Init();
    TEST_ASSERT(Vbl_CheckAppValid() == FALSE);
}

/**
 * @brief  Dcm 会话切换。
 */
static void test_dcm(void)
{
    uint8 request[2] = { 0x10U, 0x03U };
    PduInfoType info;

    TEST_BEGIN("Dcm session control 0x10");

    Dcm_Init();
    info.SduDataPtr = request;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 2U;

    Dcm_RxIndication(0U, &info);
    TEST_ASSERT_EQ(0x03, Dcm_GetActiveSession());
}

/**
 * @brief  Scm CPU 负载采样。
 */
static void test_scm(void)
{
    uint8 load = 0U;
    uint8 i;

    TEST_BEGIN("Scm CPU load");

    Scm_Init();
    for (i = 0U; i < 10U; ++i) {
        Scm_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, Scm_GetCpuLoad(&load));
    TEST_ASSERT(load <= 100U);
}

/**
 * @brief  AES-CMAC RFC 4493 空消息测试向量与 E2E Profile 01 回环。
 */
static void test_crypto(void)
{
    static const uint8 key[16] = {
        0x2bU, 0x7eU, 0x15U, 0x16U, 0x28U, 0xaeU, 0xd2U, 0xa6U,
        0xabU, 0xf7U, 0x15U, 0x88U, 0x09U, 0xcfU, 0x4fU, 0x3cU
    };
    static const uint8 expected[16] = {
        0xbbU, 0x1dU, 0x69U, 0x29U, 0xe9U, 0x59U, 0x37U, 0x28U,
        0x7fU, 0xa3U, 0x7dU, 0x12U, 0x9bU, 0x75U, 0x67U, 0x46U
    };
    uint8 mac[16];
    uint32 macLength = 16U;
    uint8 frame[8] = { 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U };
    uint8 txCounter = 0U;
    uint8 rxCounter = 0U;
    uint8 status = E2E_STATUS_ERROR;

    TEST_BEGIN("Crypto AES-CMAC / E2E");

    Crypto_Init();
    KeyM_Init();
    TEST_ASSERT_EQ(E_OK, KeyM_SetKey(0U, key, 16U));
    TEST_ASSERT_EQ(E_OK, Crypto_MacGenerate(0U, NULL_PTR, 0U, mac, &macLength));
    TEST_ASSERT_EQ(16, macLength);
    TEST_ASSERT_MEM(expected, mac, 16U);

    E2E_Init();
    TEST_ASSERT_EQ(E_OK, E2E_Protect(E2E_PROFILE_01, frame, 8U, &txCounter));
    TEST_ASSERT_EQ(E_OK, E2E_Check(E2E_PROFILE_01, frame, 8U, &rxCounter, &status));
    TEST_ASSERT_EQ(E2E_STATUS_OK, status);
}

/**
 * @brief  UdpNm 状态机与用户数据。
 */
static void test_udpnm(void)
{
    uint8 data[4] = { 1U, 2U, 3U, 4U };

    TEST_BEGIN("UdpNm network request/state");

    UdpNm_Init();
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRequest(0U));
    UdpNm_MainFunction();
    TEST_ASSERT_EQ(UDPNM_STATE_NORMAL, UdpNm_GetState(0U));
    TEST_ASSERT_EQ(E_OK, UdpNm_SetUserData(0U, data, 4U));
    TEST_ASSERT_EQ(E_OK, UdpNm_NetworkRelease(0U));
}

/**
 * @brief  J1939Rm 请求入队/发送。
 */
static void test_j1939rm(void)
{
    uint8 data[8] = { 0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U };

    TEST_BEGIN("J1939Rm request/transmit");

    J1939Rm_Init();
    TEST_ASSERT_EQ(E_OK, J1939Rm_Request(0xFECAU, 6U, 0xFFU, data, 8U));
    J1939Rm_MainFunction();
    TEST_ASSERT_EQ(J1939RM_STATUS_SENT, J1939Rm_GetStatus(0xFECAU));
}

/**
 * @brief  BSW 测试入口。
 */
void run_bsw_tests(void)
{
    test_det();
    test_com_rx();
    test_com_tx_chain();
    test_comxf();
    test_ipdum();
    test_mcal();
    test_time();
    test_wdgm();
    test_dem();
    test_nvm();
    test_vbl();
    test_dcm();
    test_scm();
    test_crypto();
    test_udpnm();
    test_j1939rm();
}
