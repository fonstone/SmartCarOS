/**
 * @file    test_diag_stack.c
 * @brief   BSW 诊断栈补全测试（Dcm/Dem/FiM/Dlt/Det/J1939Dcm/DoIP）。
 */

#include "test_framework.h"

#include <string.h>

#include "Bsw_Config.h"
#include "Det.h"
#include "ComM.h"
#include "Dcm.h"
#include "Dem.h"
#include "FiM.h"
#include "Dlt.h"
#include "J1939Dcm.h"
#include "DoIP.h"
#include "PduR.h"
#include "Can.h"
#include "CanIf.h"
#include "CanTp.h"
#include "Fee.h"
#include "Ea.h"
#include "MemIf.h"
#include "NvM.h"

static uint32 Test_DetCallbackCount;

static void Test_DetCallback(uint16 moduleId, uint8 instanceId, uint8 apiId,
                             uint8 errorId)
{
    (void)moduleId;
    (void)instanceId;
    (void)apiId;
    (void)errorId;
    ++Test_DetCallbackCount;
}

static void Test_InitDiagTransport(void)
{
    Can_Init();
    CanIf_Init();
    PduR_Init();
    CanTp_Init();
    (void)Can_SetControllerMode(0U, CAN_MODE_NORMAL);
}

static void Test_DcmSend(const uint8 *data, uint16 length)
{
    PduInfoType info;

    info.SduDataPtr = (uint8 *)data;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = length;
    Dcm_RxIndication(0U, &info);
}

static void Test_DcmReadResponse(uint8 *buffer, uint16 *length)
{
    TEST_ASSERT_EQ(E_OK, Dcm_GetLastResponse(buffer, length));
}

static void Test_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8U);
    data[1] = (uint8)(value & 0xFFU);
}

static uint16 Test_BuildDoIPFrame(uint8 *frame, uint16 payloadType,
                                  const uint8 *payload, uint16 payloadLen)
{
    uint16 i;

    frame[0] = DOIP_PROTOCOL_VERSION;
    frame[1] = DOIP_INVERSE_PROTOCOL_VERSION;
    Test_WriteBe16(&frame[2], payloadType);
    frame[4] = (uint8)((payloadLen >> 24U) & 0xFFU);
    frame[5] = (uint8)((payloadLen >> 16U) & 0xFFU);
    frame[6] = (uint8)((payloadLen >> 8U) & 0xFFU);
    frame[7] = (uint8)(payloadLen & 0xFFU);
    for (i = 0U; i < payloadLen; ++i) {
        frame[8U + i] = payload[i];
    }
    return (uint16)(8U + payloadLen);
}

/**
 * @brief  Dcm 会话、S3 定时、多级安全访问、NRC 与 DID 读写。
 */
static void test_dcm_session_security_services(void)
{
    uint8 req[32];
    uint8 resp[64];
    uint16 respLen = 0U;
    uint32 seed = 0UL;
    uint32 key = 0UL;
    uint8 level = 0U;
    uint8 i;
    uint16 j;
    static const uint8 vin[17] = {
        (uint8)'T', (uint8)'E', (uint8)'S', (uint8)'T', (uint8)'V', (uint8)'I',
        (uint8)'N', (uint8)'0', (uint8)'0', (uint8)'0', (uint8)'0', (uint8)'0',
        (uint8)'0', (uint8)'0', (uint8)'0', (uint8)'0', (uint8)'1'
    };

    TEST_BEGIN("Dcm session/timing/security/services");

    Det_Init();
    ComM_Init();
    Dem_Init();
    Test_InitDiagTransport();
    Dcm_Init();

    /* 安全系统会话 0x04。 */
    req[0] = 0x10U;
    req[1] = 0x04U;
    Test_DcmSend(req, 2U);
    TEST_ASSERT_EQ(DCM_SAFETY_SYSTEM_SESSION, Dcm_GetActiveSession());
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT(respLen >= 2U);
    TEST_ASSERT_EQ(0x50U, resp[0]);
    TEST_ASSERT_EQ(0x04U, resp[1]);

    /* S3 5000ms 边界：499 周期仍保持，500 周期回到默认会话。 */
    TEST_ASSERT_EQ(E_OK, Dcm_SetActiveSession(DCM_EXTENDED_SESSION));
    for (j = 0U; j < 499U; ++j) {
        Dcm_MainFunction();
    }
    TEST_ASSERT_EQ(DCM_EXTENDED_SESSION, Dcm_GetActiveSession());
    Dcm_MainFunction();
    TEST_ASSERT_EQ(DCM_DEFAULT_SESSION, Dcm_GetActiveSession());

    /* 安全等级 3：0x05 请求种子、0x06 发送密钥。 */
    TEST_ASSERT_EQ(E_OK, Dcm_SetActiveSession(DCM_EXTENDED_SESSION));
    req[0] = 0x27U;
    req[1] = 0x05U;
    Test_DcmSend(req, 2U);
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT_EQ(6U, respLen);
    TEST_ASSERT_EQ(0x67U, resp[0]);
    TEST_ASSERT_EQ(0x05U, resp[1]);
    seed = ((uint32)resp[2] << 24U) | ((uint32)resp[3] << 16U) |
           ((uint32)resp[4] << 8U) | (uint32)resp[5];
    key = seed ^ 0x3C3C3C3CUL;
    req[0] = 0x27U;
    req[1] = 0x06U;
    req[2] = (uint8)(key >> 24U);
    req[3] = (uint8)((key >> 16U) & 0xFFU);
    req[4] = (uint8)((key >> 8U) & 0xFFU);
    req[5] = (uint8)(key & 0xFFU);
    Test_DcmSend(req, 6U);
    TEST_ASSERT_EQ(E_OK, Dcm_GetSecurityLevel(&level));
    TEST_ASSERT_EQ(DCM_SECURITY_LEVEL_3, level);

    /* 错误密钥返回 0x35，且不保持解锁。 */
    TEST_ASSERT_EQ(E_OK, Dcm_SetActiveSession(DCM_EXTENDED_SESSION));
    req[0] = 0x27U;
    req[1] = 0x01U;
    Test_DcmSend(req, 2U);
    Test_DcmReadResponse(resp, &respLen);
    seed = ((uint32)resp[2] << 24U) | ((uint32)resp[3] << 16U) |
           ((uint32)resp[4] << 8U) | (uint32)resp[5];
    key = (seed ^ 0x5A5A5A5AUL) ^ 0x00000001UL;
    req[0] = 0x27U;
    req[1] = 0x02U;
    req[2] = (uint8)(key >> 24U);
    req[3] = (uint8)((key >> 16U) & 0xFFU);
    req[4] = (uint8)((key >> 8U) & 0xFFU);
    req[5] = (uint8)(key & 0xFFU);
    Test_DcmSend(req, 6U);
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT_EQ(3U, respLen);
    TEST_ASSERT_EQ(0x7FU, resp[0]);
    TEST_ASSERT_EQ(0x27U, resp[1]);
    TEST_ASSERT_EQ(DCM_NRC_INVALID_KEY, resp[2]);
    TEST_ASSERT_EQ(E_OK, Dcm_GetSecurityLevel(&level));
    TEST_ASSERT_EQ(DCM_SECURITY_LEVEL_NONE, level);

    /* 未解锁写 VIN -> 0x33；解锁后写入并回读。 */
    req[0] = 0x2EU;
    req[1] = 0xF1U;
    req[2] = 0x90U;
    for (i = 0U; i < 17U; ++i) {
        req[3U + i] = vin[i];
    }
    Test_DcmSend(req, 20U);
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT_EQ(3U, respLen);
    TEST_ASSERT_EQ(0x7FU, resp[0]);
    TEST_ASSERT_EQ(0x2EU, resp[1]);
    TEST_ASSERT_EQ(DCM_NRC_SECURITY_ACCESS_DENIED, resp[2]);

    req[0] = 0x27U;
    req[1] = 0x01U;
    Test_DcmSend(req, 2U);
    Test_DcmReadResponse(resp, &respLen);
    seed = ((uint32)resp[2] << 24U) | ((uint32)resp[3] << 16U) |
           ((uint32)resp[4] << 8U) | (uint32)resp[5];
    key = seed ^ 0x5A5A5A5AUL;
    req[0] = 0x27U;
    req[1] = 0x02U;
    req[2] = (uint8)(key >> 24U);
    req[3] = (uint8)((key >> 16U) & 0xFFU);
    req[4] = (uint8)((key >> 8U) & 0xFFU);
    req[5] = (uint8)(key & 0xFFU);
    Test_DcmSend(req, 6U);

    req[0] = 0x2EU;
    req[1] = 0xF1U;
    req[2] = 0x90U;
    for (i = 0U; i < 17U; ++i) {
        req[3U + i] = vin[i];
    }
    Test_DcmSend(req, 20U);
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT_EQ(3U, respLen);
    TEST_ASSERT_EQ(0x6EU, resp[0]);

    req[0] = 0x22U;
    req[1] = 0xF1U;
    req[2] = 0x90U;
    Test_DcmSend(req, 3U);
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT_EQ(20U, respLen);
    TEST_ASSERT_EQ(0x62U, resp[0]);
    TEST_ASSERT_MEM(vin, &resp[3], 17U);
}

/**
 * @brief  Dcm P2/P2* 待处理响应、0x19 冻结帧/扩展数据、0x11 子功能与 DoIP 端到端。
 */
static void test_dcm_pending_dtc_doip(void)
{
    uint8 req[32];
    uint8 resp[64];
    uint16 respLen = 0U;
    uint32 dtc = 0UL;
    uint8 status = 0U;
    uint32 errorsBefore;
    uint8 frame[64];
    uint8 payload[16];
    uint16 frameLen;
    PduInfoType info;
    DoIP_StatisticsType statsBefore;
    DoIP_StatisticsType statsAfter;
    DoIP_ConnectionStateType conn = DOIP_CONNECTION_STATE_CLOSED;
    uint8 i;
    uint16 j;

    TEST_BEGIN("Dcm pending/DTC services/DoIP end-to-end");

    Det_Init();
    ComM_Init();
    Dem_Init();
    Test_InitDiagTransport();
    Dcm_Init();

    /* P2 50ms 后发送 0x78，P2* 5000ms 后超时上报内部错误。 */
    errorsBefore = Det_GetErrorCount();
    TEST_ASSERT_EQ(E_OK, Dcm_RequestPending(0x22U));
    TEST_ASSERT(Dcm_IsResponsePending() == TRUE);
    for (i = 0U; i < 4U; ++i) {
        Dcm_MainFunction();
    }
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT((respLen < 3U) || (resp[0] != 0x7FU));
    Dcm_MainFunction();
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT_EQ(3U, respLen);
    TEST_ASSERT_EQ(0x7FU, resp[0]);
    TEST_ASSERT_EQ(0x22U, resp[1]);
    TEST_ASSERT_EQ(DCM_NRC_RESPONSE_PENDING, resp[2]);
    for (j = 0U; j < 499U; ++j) {
        Dcm_MainFunction();
    }
    TEST_ASSERT(Dcm_IsResponsePending() == TRUE);
    Dcm_MainFunction();
    TEST_ASSERT(Dcm_IsResponsePending() == FALSE);
    TEST_ASSERT(Det_GetErrorCount() > errorsBefore);

    /* 超时/未请求时 CompletePending 不得发送无主响应。 */
    {
        uint8 stale[3];
        uint16 staleLen = 0U;
        uint8 late[2] = { 0x62U, 0xF1U };

        Test_DcmReadResponse(stale, &staleLen);
        errorsBefore = Det_GetErrorCount();
        Dcm_CompletePending(late, 2U);
        Test_DcmReadResponse(resp, &respLen);
        TEST_ASSERT_EQ(staleLen, respLen);
        TEST_ASSERT_MEM(stale, resp, staleLen);
        TEST_ASSERT(Det_GetErrorCount() > errorsBefore);
    }

    /* 0x19 0x04 冻结帧与 0x06 扩展数据。 */
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_FAILED);
    }
    TEST_ASSERT_EQ(E_OK, Dem_GetDTCByIndex(0U, &dtc, &status));
    req[0] = 0x19U;
    req[1] = 0x04U;
    req[2] = (uint8)((dtc >> 16U) & 0xFFU);
    req[3] = (uint8)((dtc >> 8U) & 0xFFU);
    req[4] = (uint8)(dtc & 0xFFU);
    req[5] = 0x01U;
    Test_DcmSend(req, 6U);
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT_EQ(16U, respLen);
    TEST_ASSERT_EQ(0x59U, resp[0]);
    TEST_ASSERT_EQ(0x04U, resp[1]);
    TEST_ASSERT_EQ(req[2], resp[2]);
    TEST_ASSERT_EQ(req[3], resp[3]);
    TEST_ASSERT_EQ(req[4], resp[4]);
    TEST_ASSERT_EQ(status, resp[5]);
    TEST_ASSERT_EQ(0x01U, resp[6]);

    req[0] = 0x19U;
    req[1] = 0x06U;
    req[5] = 0x01U;
    Test_DcmSend(req, 6U);
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT_EQ(12U, respLen);
    TEST_ASSERT_EQ(0x59U, resp[0]);
    TEST_ASSERT_EQ(0x06U, resp[1]);
    TEST_ASSERT_EQ(req[2], resp[2]);
    TEST_ASSERT_EQ(req[3], resp[3]);
    TEST_ASSERT_EQ(req[4], resp[4]);
    TEST_ASSERT_EQ(status, resp[5]);

    /* ECUReset 0x04 支持并在响应后复位会话。 */
    req[0] = 0x11U;
    req[1] = 0x04U;
    Test_DcmSend(req, 2U);
    Test_DcmReadResponse(resp, &respLen);
    TEST_ASSERT_EQ(2U, respLen);
    TEST_ASSERT_EQ(0x51U, resp[0]);
    TEST_ASSERT_EQ(0x04U, resp[1]);
    Dcm_MainFunction();
    TEST_ASSERT_EQ(DCM_DEFAULT_SESSION, Dcm_GetActiveSession());

    /* DoIP 诊断消息透传到 Dcm 并将 UDS 响应返回 DoIP。 */
    Det_Init();
    ComM_Init();
    Dem_Init();
    Dcm_Init();
    DoIP_Init();
    Test_WriteBe16(&payload[0], DOIP_LOGICAL_ADDRESS_TESTER);
    payload[2] = 0x00U;
    payload[3] = 0x00U;
    payload[4] = 0x00U;
    payload[5] = 0x00U;
    payload[6] = 0x00U;
    frameLen = Test_BuildDoIPFrame(frame, DOIP_PT_ROUTING_ACTIVATION_REQUEST,
                                   payload, 7U);
    info.SduDataPtr = frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = frameLen;
    DoIP_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, DoIP_GetConnectionState(0U, &conn));
    TEST_ASSERT_EQ(DOIP_CONNECTION_STATE_ACTIVE, conn);
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&statsBefore));

    Test_WriteBe16(&payload[0], DOIP_LOGICAL_ADDRESS_TESTER);
    Test_WriteBe16(&payload[2], DOIP_LOGICAL_ADDRESS_ENTITY);
    payload[4] = 0x10U;
    payload[5] = 0x03U;
    frameLen = Test_BuildDoIPFrame(frame, DOIP_PT_DIAGNOSTIC_MESSAGE,
                                   payload, 6U);
    info.SduLength = frameLen;
    DoIP_RxIndication(0U, &info);
    TEST_ASSERT_EQ(DCM_EXTENDED_SESSION, Dcm_GetActiveSession());
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&statsAfter));
    TEST_ASSERT(statsAfter.TxFrames >= (statsBefore.TxFrames + 2UL));

    /* 待处理响应保存 DoIP 源上下文，期间到达的 CAN 请求不得改变响应路由。 */
    TEST_ASSERT_EQ(E_OK, Dcm_RequestPending(0x22U));
    req[0] = 0x3EU;
    req[1] = 0x00U;
    Test_DcmSend(req, 2U);
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&statsBefore));
    {
        uint8 pendingResp[2] = { 0x62U, 0xF1U };
        Dcm_CompletePending(pendingResp, 2U);
    }
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&statsAfter));
    TEST_ASSERT(statsAfter.TxFrames > statsBefore.TxFrames);
    TEST_ASSERT_EQ(E_OK, DoIP_SetPowerMode(DOIP_POWER_MODE_NOT_READY));
    {
        uint8 powerMode = DOIP_POWER_MODE_READY;
        TEST_ASSERT_EQ(E_OK, DoIP_GetPowerMode(&powerMode));
        TEST_ASSERT_EQ(DOIP_POWER_MODE_NOT_READY, powerMode);
    }

    /* DoIP 规范别名与连接状态回调。 */
    DoIP_TcpConnState(1U, TRUE);
    TEST_ASSERT_EQ(E_OK, DoIP_GetConnectionState(1U, &conn));
    TEST_ASSERT_EQ(DOIP_CONNECTION_STATE_ACTIVE, conn);
    DoIP_TcpConnState(1U, FALSE);
    TEST_ASSERT_EQ(E_OK, DoIP_GetConnectionState(1U, &conn));
    TEST_ASSERT_EQ(DOIP_CONNECTION_STATE_CLOSED, conn);
    info.SduDataPtr = frame;
    info.SduLength = frameLen;
    DoIP_TcpRxIndication(0U, frame, frameLen);
    DoIP_UdpRxIndication(frame, 8U, NULL_PTR);
    TEST_ASSERT_EQ(E_OK, DoIP_SendDiagResp(0U, &info));
}

/**
 * @brief  Dem 去抖/恢复/老化/冻结帧/FiM 联动/NvM 持久化。
 */
static void test_dem_lifecycle_freeze_fim_nvm(void)
{
    uint8 status = 0U;
    uint32 dtc = 0UL;
    uint8 ff[4];
    uint8 ff2[4];
    uint16 ffLen = 0U;
    uint8 ext[8];
    uint8 extLen = 0U;
    boolean perm = TRUE;
    uint8 fimStatus = 0U;
    uint16 inhibited = 0U;
    uint8 i;

    TEST_BEGIN("Dem debounce/aging/freeze/FiM/NvM");

    Det_Init();
    Dem_Init();
    FiM_Init();

    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(0U, &status));
    TEST_ASSERT((status & DEM_STATUS_TEST_NOT_COMPLETED_SINCE_LAST_CLEAR) != 0U);
    TEST_ASSERT((status & DEM_STATUS_TEST_NOT_COMPLETED_THIS_OPERATION_CYCLE) != 0U);

    /* 瞬时故障：置 pending 但不确认；恢复后清除 pending。 */
    (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_FAILED);
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(0U, &status));
    TEST_ASSERT((status & DEM_STATUS_PENDING_DTC) != 0U);
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) == 0U);
    (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_PASSED);
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(0U, &status));
    TEST_ASSERT((status & DEM_STATUS_PENDING_DTC) == 0U);
    TEST_ASSERT((status & DEM_STATUS_TEST_FAILED) == 0U);

    /* 持续故障：去抖确认、冻结帧、FiM 抑制。 */
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_FAILED);
    }
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(0U, &status));
    TEST_ASSERT((status & DEM_STATUS_TEST_FAILED) != 0U);
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) != 0U);
    TEST_ASSERT((status & DEM_STATUS_WARNING_INDICATOR_REQUESTED) != 0U);
    TEST_ASSERT_EQ(E_OK, FiM_GetFunctionPermission(0U, &perm));
    TEST_ASSERT(perm == FALSE);
    TEST_ASSERT_EQ(E_OK, FiM_GetFunctionStatus(0U, &fimStatus));
    TEST_ASSERT((fimStatus & FIM_STATUS_INHIBITED) != 0U);
    TEST_ASSERT_EQ(E_OK, FiM_GetInhibitedCount(&inhibited));
    TEST_ASSERT(inhibited >= 1U);

    TEST_ASSERT_EQ(E_OK, Dem_GetDTCByIndex(0U, &dtc, &status));
    TEST_ASSERT_EQ(E_OK, Dem_GetFreezeFrame(0U, ff, 4U));
    TEST_ASSERT_EQ(E_OK, Dem_GetFreezeFrameData(dtc, 1U, ff2, &ffLen));
    TEST_ASSERT_EQ(4U, ffLen);
    TEST_ASSERT_MEM(ff, ff2, 4U);
    TEST_ASSERT_EQ(E_OK, Dem_GetExtendedData(dtc, ext, &extLen));
    TEST_ASSERT_EQ(4U, extLen);
    TEST_ASSERT_EQ(status, ext[3]);

    /* 恢复去抖：3 次 PASSED 才清除 testFailed，confirmed 保留。 */
    (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_PASSED);
    (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_PASSED);
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(0U, &status));
    TEST_ASSERT((status & DEM_STATUS_TEST_FAILED) != 0U);
    (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_PASSED);
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(0U, &status));
    TEST_ASSERT((status & DEM_STATUS_TEST_FAILED) == 0U);
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) != 0U);
    TEST_ASSERT_EQ(E_OK, FiM_GetFunctionPermission(0U, &perm));
    TEST_ASSERT(perm == FALSE);

    /* 清除 DTC 后 FiM 立即解除抑制。 */
    TEST_ASSERT_EQ(E_OK, Dem_ClearDtc(dtc));
    TEST_ASSERT_EQ(E_OK, Dem_GetDTCStatus(dtc, &status));
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) == 0U);
    TEST_ASSERT_EQ(E_OK, FiM_GetFunctionPermission(0U, &perm));
    TEST_ASSERT(perm == TRUE);

    /* CycleEnd 老化：event1 恢复后 20 个无故障周期清除 confirmed。 */
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(1U, DEM_EVENT_STATUS_FAILED);
    }
    Dem_CycleEnd();
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(1U, &status));
    TEST_ASSERT((status & DEM_STATUS_TEST_FAILED_THIS_OPERATION_CYCLE) == 0U);
    TEST_ASSERT((status & DEM_STATUS_TEST_NOT_COMPLETED_THIS_OPERATION_CYCLE) != 0U);
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(1U, DEM_EVENT_STATUS_PASSED);
    }
    for (i = 0U; i < 20U; ++i) {
        Dem_CycleEnd();
    }
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(1U, &status));
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) == 0U);

    /* FiM 在 Dem 已有确认故障时初始化也必须得到正确抑制计数。 */
    Det_Init();
    Dem_Init();
    FiM_Init();
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_FAILED);
    }
    FiM_Init();
    TEST_ASSERT_EQ(E_OK, FiM_GetInhibitedCount(&inhibited));
    TEST_ASSERT(inhibited >= 1U);

    /* NvM 掉电恢复：event2 状态与冻结帧写入并恢复。 */
    Fee_Init();
    Ea_Init();
    MemIf_Init();
    NvM_Init();
    Det_Init();
    Dem_Init();
    FiM_Init();
    for (i = 0U; i < 20U; ++i) {
        NvM_MainFunction();
    }
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(2U, DEM_EVENT_STATUS_FAILED);
    }
    TEST_ASSERT_EQ(E_OK, Dem_GetDTCByIndex(2U, &dtc, &status));
    TEST_ASSERT_EQ(E_OK, Dem_GetFreezeFrameData(dtc, 1U, ff2, &ffLen));
    Dem_MainFunction();
    Dem_MainFunction();
    for (i = 0U; i < 30U; ++i) {
        NvM_MainFunction();
    }
    Dem_DeInit();
    Dem_Init();
    for (i = 0U; i < 30U; ++i) {
        NvM_MainFunction();
    }
    for (i = 0U; i < 5U; ++i) {
        Dem_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(2U, &status));
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) != 0U);
    TEST_ASSERT_EQ(E_OK, Dem_GetDTCByIndex(2U, &dtc, &status));
    TEST_ASSERT_EQ(E_OK, Dem_GetFreezeFrameData(dtc, 1U, ff, &ffLen));
    TEST_ASSERT_MEM(ff2, ff, 4U);

    /* 恢复尚未完成时先上报的新故障必须保留，并与持久化 DTC 合并。 */
    Dem_DeInit();
    Dem_Init();
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(3U, DEM_EVENT_STATUS_FAILED);
    }
    for (i = 0U; i < 80U; ++i) {
        NvM_MainFunction();
    }
    for (i = 0U; i < 5U; ++i) {
        Dem_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(2U, &status));
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) != 0U);
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(3U, &status));
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) != 0U);
}

/**
 * @brief  FiM 手动覆盖、Dlt 日志过滤/环形溢出/二进制与 Det 联动。
 */
static void test_fim_override_dlt_det(void)
{
    boolean perm = TRUE;
    uint8 status = 0U;
    uint16 count = 0U;
    uint32 before;
    uint8 binary[4] = { 0x11U, 0x22U, 0x33U, 0x44U };
    uint8 i;
    Dlt_StatisticsType stats;

    TEST_BEGIN("FiM override / Dlt filter ring / Det linkage");

    Det_Init();
    Dem_Init();
    FiM_Init();
    TEST_ASSERT_EQ(E_OK, FiM_SetFunctionPermission(1U, FALSE));
    TEST_ASSERT_EQ(E_OK, FiM_GetFunctionPermission(1U, &perm));
    TEST_ASSERT(perm == FALSE);
    TEST_ASSERT_EQ(E_OK, FiM_GetFunctionStatus(1U, &status));
    TEST_ASSERT((status & FIM_STATUS_INHIBITED) != 0U);
    TEST_ASSERT((status & FIM_STATUS_OVERRIDE_ACTIVE) != 0U);
    TEST_ASSERT_EQ(E_OK, FiM_GetInhibitedCount(&count));
    TEST_ASSERT(count >= 1U);

    Det_Init();
    Dlt_Init();
    Det_Start();
    Det_Clear();
    TEST_ASSERT(Dlt_IsInitialized() == TRUE);
    TEST_ASSERT_EQ(E_OK, Dlt_SendLog(0x100U, 11UL));
    TEST_ASSERT_EQ(E_OK, Dlt_SendLogLevel(0x101U, DLT_SEVERITY_WARN, 22UL));
    TEST_ASSERT_EQ(E_OK, Dlt_SendString(0x102U, "diag"));
    TEST_ASSERT_EQ(E_OK, Dlt_SendBinary(0x103U, DLT_SEVERITY_ERROR, binary, 4U));
    before = Dlt_GetMessageCount();
    TEST_ASSERT(before >= 4UL);

    TEST_ASSERT_EQ(E_OK, Dlt_SetSeverityThreshold(DLT_SEVERITY_WARN));
    TEST_ASSERT_EQ(E_OK, Dlt_SendLogLevel(0x104U, DLT_SEVERITY_DEBUG, 1UL));
    TEST_ASSERT_EQ(before, Dlt_GetMessageCount());
    TEST_ASSERT_EQ(E_OK, Dlt_SendLogLevel(0x105U, DLT_SEVERITY_ERROR, 2UL));
    TEST_ASSERT_EQ(before + 1UL, Dlt_GetMessageCount());
    TEST_ASSERT_EQ(E_OK, Dlt_GetStatistics(&stats));
    TEST_ASSERT(stats.FilteredMessages >= 1UL);
    TEST_ASSERT(stats.PendingMessages >= 1UL);

    TEST_ASSERT_EQ(E_OK, Dlt_SetSeverityThreshold(DLT_SEVERITY_VERBOSE));
    for (i = 0U; i < 40U; ++i) {
        TEST_ASSERT_EQ(E_OK, Dlt_SendLog((uint16)(0x200U + i), (uint32)i));
    }
    TEST_ASSERT(Dlt_GetLostCount() >= 8UL);
    TEST_ASSERT_EQ(E_OK, Dlt_GetStatistics(&stats));
    TEST_ASSERT(stats.LostMessages >= 8UL);
    for (i = 0U; i < 20U; ++i) {
        Dlt_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, Dlt_GetStatistics(&stats));
    TEST_ASSERT_EQ(0UL, stats.PendingMessages);
    TEST_ASSERT(stats.OutputFrames >= 1UL);

    /* 32 字节二进制日志与 INT32_MIN 格式化不产生溢出/截断。 */
    {
        uint8 binary32[32];
        for (i = 0U; i < 32U; ++i) {
            binary32[i] = i;
        }
        TEST_ASSERT_EQ(E_OK, Dlt_SendBinary(0x106U, DLT_SEVERITY_INFO,
                                            binary32, 32U));
        TEST_ASSERT_EQ(E_OK, Dlt_Log(DLT_SEVERITY_ERROR, 0x107U,
                                     "min=%d", -2147483647 - 1));
    }

    /* Det 上报同步写入 Dlt 并触发回调。 */
    before = Dlt_GetMessageCount();
    Test_DetCallbackCount = 0UL;
    Det_SetCallback(Test_DetCallback);
    TEST_ASSERT_EQ(E_OK, Det_ReportError(BSW_MODULE_ID_COM, 0U, 1U, 2U));
    TEST_ASSERT_EQ(before + 1UL, Dlt_GetMessageCount());
    TEST_ASSERT_EQ(1UL, Test_DetCallbackCount);
    Det_SetCallback(NULL_PTR);
}

/**
 * @brief  J1939Dcm DM1/DM2 多帧、DM3/DM11 清除、DM12 与广播周期。
 */
static void test_j1939dcm_dm_frames(void)
{
    uint8 req[8];
    uint8 frame[8];
    uint8 frameLen = 0U;
    uint8 status = 0U;
    uint32 dtc = 0UL;
    uint32 dm1Before;
    PduInfoType info;
    J1939Dcm_StatisticsType stats;
    uint8 i;

    TEST_BEGIN("J1939Dcm DM1/DM2/DM3/DM11/DM12");

    Det_Init();
    Dem_Init();
    J1939Dcm_Init();
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_FAILED);
        (void)Dem_ReportErrorStatus(1U, DEM_EVENT_STATUS_FAILED);
    }

    /* DM1 请求：两个活动 DTC 分两帧发送。 */
    (void)memset(req, 0, sizeof(req));
    req[1] = 0xCAU;
    req[2] = 0xFEU;
    info.SduDataPtr = req;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 4U;
    TEST_ASSERT_EQ(E_OK, J1939Dcm_RxIndication(0U, &info));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetStatistics(&stats));
    TEST_ASSERT(stats.Dm1Frames >= 2UL);
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetLastFrame(frame, &frameLen));
    TEST_ASSERT_EQ(8U, frameLen);
    TEST_ASSERT((frame[0] & (J1939DCM_LAMP_MIL_ON |
                             J1939DCM_LAMP_AWL_ON)) != 0U);
    TEST_ASSERT_EQ(0xFFU, frame[6]);
    TEST_ASSERT_EQ(0xFFU, frame[7]);

    /* DM2 历史故障：event0 恢复为历史故障，经 0xEA00 请求 PGN 解包发送。 */
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_PASSED);
    }
    (void)memset(req, 0, sizeof(req));
    req[1] = 0x00U;
    req[2] = 0xEAU;
    req[3] = 0x00U;
    req[4] = 0xCBU;
    req[5] = 0xFEU;
    req[6] = 0x00U;
    info.SduLength = 8U;
    TEST_ASSERT_EQ(E_OK, J1939Dcm_RxIndication(0U, &info));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetStatistics(&stats));
    TEST_ASSERT(stats.Dm2Frames >= 1UL);
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetLastFrame(frame, &frameLen));
    TEST_ASSERT_EQ(0x01U, frame[2]);
    TEST_ASSERT_EQ(0x0AU, frame[3]);
    TEST_ASSERT_EQ(0x01U, frame[4]);

    /* DM3 仅清除历史 DTC，活动 DTC 保留。 */
    (void)memset(req, 0, sizeof(req));
    req[1] = 0xCCU;
    req[2] = 0xFEU;
    info.SduLength = 4U;
    TEST_ASSERT_EQ(E_OK, J1939Dcm_RxIndication(0U, &info));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetStatistics(&stats));
    TEST_ASSERT(stats.Dm3Requests >= 1UL);
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(0U, &status));
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) == 0U);
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(1U, &status));
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) != 0U);

    /* DM11 清除全部 DTC。 */
    (void)memset(req, 0, sizeof(req));
    req[1] = 0xD3U;
    req[2] = 0xFEU;
    TEST_ASSERT_EQ(E_OK, J1939Dcm_RxIndication(0U, &info));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetStatistics(&stats));
    TEST_ASSERT(stats.Dm11Requests >= 1UL);
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(1U, &status));
    TEST_ASSERT((status & DEM_STATUS_CONFIRMED_DTC) == 0U);

    /* DM12 器件标识请求。 */
    (void)memset(req, 0, sizeof(req));
    req[1] = 0x0CU;
    req[2] = 0xFEU;
    TEST_ASSERT_EQ(E_OK, J1939Dcm_RxIndication(0U, &info));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetStatistics(&stats));
    TEST_ASSERT(stats.Dm12Responses >= 1UL);
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetLastFrame(frame, &frameLen));
    TEST_ASSERT_EQ(8U, frameLen);

    /* 广播周期可配置，按主函数周期推进。 */
    for (i = 0U; i < 3U; ++i) {
        (void)Dem_ReportErrorStatus(0U, DEM_EVENT_STATUS_FAILED);
    }
    TEST_ASSERT_EQ(E_OK, J1939Dcm_SetBroadcastPeriod(100UL));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetStatistics(&stats));
    dm1Before = stats.Dm1Frames;
    for (i = 0U; i < 10U; ++i) {
        J1939Dcm_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetStatistics(&stats));
    TEST_ASSERT(stats.Dm1Frames > dm1Before);
    TEST_ASSERT_EQ(E_OK, Dem_GetDTCByIndex(0U, &dtc, &status));
}

/**
 * @brief  诊断栈补全测试入口。
 */
void run_diag_stack_tests(void)
{
    test_dcm_session_security_services();
    test_dcm_pending_dtc_doip();
    test_dem_lifecycle_freeze_fim_nvm();
    test_fim_override_dlt_det();
    test_j1939dcm_dm_frames();
}
