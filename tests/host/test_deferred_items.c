/**
 * @file    test_deferred_items.c
 * @brief   延后项补全专项验证：通信/网络管理/诊断/存储栈。
 */

#include "test_framework.h"
#include "Det.h"
#include "Dcm.h"
#include "Dem.h"
#include "Dlt.h"
#include "FiM.h"
#include "J1939Dcm.h"
#include "DoIP.h"
#include "SomeIp.h"
#include "Dds.h"
#include "EthTSyn.h"
#include "EthIf.h"
#include "TcpIp.h"
#include "PduR.h"
#include "Can.h"
#include "CanIf.h"
#include "CanTp.h"
#include "CanNm.h"
#include "OsekNM.h"
#include "J1939Nm.h"
#include "ComM.h"
#include "NvM.h"
#include "Fee.h"
#include "Ea.h"
#include "Fls.h"
#include "Eep.h"
#include "Vbl.h"
#include "Bsw_Vin.h"
#include "Crypto.h"
#include "KeyM.h"

#include <string.h>

/*------------------------------------------------------------------------------
 * 公共测试辅助
 *----------------------------------------------------------------------------*/
static uint8   Test_DltOut[256];
static uint16  Test_DltOutLen;

/* 强符号覆盖 Dlt 弱 HAL 以捕获输出帧。 */
void Dlt_Hal_Output(const uint8 *data, uint16 len)
{
    uint16 copyLen = len;

    if (copyLen > (uint16)sizeof(Test_DltOut)) {
        copyLen = (uint16)sizeof(Test_DltOut);
    }
    if ((data != NULL_PTR) && (copyLen > 0U)) {
        (void)memcpy(Test_DltOut, data, (size_t)copyLen);
    }
    Test_DltOutLen = copyLen;
}

static void Test_DiagInit(void)
{
    Det_Init();
    ComM_Init();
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

static uint16 Test_GetLastResp(uint8 *buffer)
{
    uint16 length = 0U;

    (void)Dcm_GetLastResponse(buffer, &length);
    return length;
}

static uint32 Test_Be32(const uint8 *data)
{
    return ((uint32)data[0] << 24U) | ((uint32)data[1] << 16U) |
           ((uint32)data[2] << 8U) | (uint32)data[3];
}

static void Test_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8U);
    data[1] = (uint8)(value & 0xFFU);
}

static void Test_WriteBe32(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value >> 24U);
    data[1] = (uint8)((value >> 16U) & 0xFFU);
    data[2] = (uint8)((value >> 8U) & 0xFFU);
    data[3] = (uint8)(value & 0xFFU);
}

static uint16 Test_BuildDoIpFrame(uint8 *frame, uint16 payloadType,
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
    return (uint16)(8U + payloadLen);
}

static uint32 Test_Crc32(const uint8 *data, uint32 len)
{
    uint32 crc = 0xFFFFFFFFUL;
    uint32 i;
    uint8 bit;

    for (i = 0U; i < len; ++i) {
        crc ^= ((uint32)data[i] << 24U);
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x80000000UL) != 0UL) {
                crc = (crc << 1U) ^ 0x04C11DB7UL;
            } else {
                crc = (crc << 1U);
            }
        }
    }
    return crc ^ 0xFFFFFFFFUL;
}

/*------------------------------------------------------------------------------
 * 诊断栈延后项
 *----------------------------------------------------------------------------*/
static void test_dlt_format_header_det(void)
{
    uint16 len;
    uint8 data[4] = { 1U, 2U, 3U, 4U };
    Det_ErrorEntryType err;
    static const char expected[] = "w=001a p=abc i=-123456789";

    TEST_BEGIN("Dlt format width/precision/long/standard header/DET");

    Det_Init();
    Dlt_Init();
    Test_DltOutLen = 0U;
    TEST_ASSERT_EQ(E_OK, Dlt_SetStandardHeader(TRUE));
    TEST_ASSERT_EQ(E_OK, Dlt_SetEcuId("ECU9"));
    TEST_ASSERT_EQ(E_OK, Dlt_Log(DLT_SEVERITY_INFO, 0x1234U,
                                 "w=%04x p=%.3s i=%ld", 0x1AU, "abcdef",
                                 -123456789L));
    Dlt_MainFunction();
    TEST_ASSERT(Test_DltOutLen > 24U);
    TEST_ASSERT_EQ((uint8)'D', Test_DltOut[0]);
    TEST_ASSERT_EQ((uint8)'L', Test_DltOut[1]);
    TEST_ASSERT_EQ((uint8)'T', Test_DltOut[2]);
    TEST_ASSERT_EQ(0x01U, Test_DltOut[3]);
    TEST_ASSERT_EQ(0x35U, Test_DltOut[4]);
    TEST_ASSERT_MEM("ECU9", &Test_DltOut[8], 4U);
    len = (uint16)((uint16)Test_DltOut[20] | ((uint16)Test_DltOut[21] << 8U));
    TEST_ASSERT_EQ((uint16)25U, len);
    TEST_ASSERT_MEM(expected, &Test_DltOut[22], 25U);

    TEST_ASSERT_EQ(E_OK, Dlt_SetStandardHeader(FALSE));
    Test_DltOutLen = 0U;
    TEST_ASSERT_EQ(E_OK, Dlt_SendLog(0x0101U, 11UL));
    Dlt_MainFunction();
    TEST_ASSERT_EQ(10U, Test_DltOutLen);
    TEST_ASSERT_EQ(0x01U, Test_DltOut[0]);
    TEST_ASSERT_EQ(0x01U, Test_DltOut[1]);
    TEST_ASSERT_EQ(0x00U, Test_DltOut[8]);
    TEST_ASSERT_EQ(0x0BU, Test_DltOut[9]);

    /* DET 细粒度：未初始化、指针、长度、数值、ID。 */
    Det_Clear();
    TEST_ASSERT_EQ(E_NOT_OK, Dlt_SendBinary(1U, 0x99U, data, 4U));
    TEST_ASSERT(Det_GetLastError(&err) == TRUE);
    TEST_ASSERT_EQ(BSW_E_PARAM_VALUE, err.ErrorId);
    Det_Clear();
    TEST_ASSERT_EQ(E_NOT_OK, Dlt_GetStatistics(NULL_PTR));
    TEST_ASSERT(Det_GetLastError(&err) == TRUE);
    TEST_ASSERT_EQ(BSW_E_PARAM_POINTER, err.ErrorId);
    Det_Clear();
    TEST_ASSERT_EQ(E_NOT_OK, Dlt_SendBinary(1U, DLT_SEVERITY_INFO, data, 0U));
    TEST_ASSERT(Det_GetLastError(&err) == TRUE);
    TEST_ASSERT_EQ(BSW_E_PARAM_LENGTH, err.ErrorId);

    Dlt_Init();
    TEST_ASSERT_EQ(E_NOT_OK, Dlt_Log(0x99U, 1U, "x"));
    TEST_ASSERT(Det_GetLastError(&err) == TRUE);
    TEST_ASSERT_EQ(BSW_E_PARAM_VALUE, err.ErrorId);
}

static void test_dcm_vin_security_confirm(void)
{
    uint8 req[32];
    uint8 resp[32];
    uint16 respLen;
    uint32 seed;
    uint32 key;
    uint8 vin[DOIP_VIN_LENGTH];
    uint16 logical = 0U;
    uint8 failed = 0U;
    uint32 delay = 0UL;
    uint32 lock = 0UL;
    uint8 txData[2] = { 0x3EU, 0x00U };
    uint8 i;
    static const char newVin[18] = "NEWVIN1234567890A";

    TEST_BEGIN("Dcm shared VIN / security lock / TX confirmation");

    Test_DiagInit();
    Det_Init();
    Dcm_Init();
    DoIP_Init();
    /* F190 写需要扩展会话 + 安全等级 1。 */
    req[0] = 0x10U;
    req[1] = 0x03U;
    Test_DcmSend(req, 2U);
    req[0] = 0x27U;
    req[1] = 0x01U;
    Test_DcmSend(req, 2U);
    respLen = Test_GetLastResp(resp);
    TEST_ASSERT_EQ(6U, respLen);
    seed = Test_Be32(&resp[2]);
    req[0] = 0x27U;
    req[1] = 0x02U;
    key = seed ^ 0x5A5A5A5AUL;
    Test_WriteBe32(&req[2], key);
    Test_DcmSend(req, 6U);
    respLen = Test_GetLastResp(resp);
    TEST_ASSERT_EQ(2U, respLen);
    TEST_ASSERT_EQ(0x67U, resp[0]);
    req[0] = 0x2EU;
    req[1] = 0xF1U;
    req[2] = 0x90U;
    for (i = 0U; i < 17U; ++i) {
        req[3U + i] = (uint8)newVin[i];
    }
    Test_DcmSend(req, 20U);
    respLen = Test_GetLastResp(resp);
    TEST_ASSERT_EQ(3U, respLen);
    TEST_ASSERT_EQ(0x6EU, resp[0]);
    TEST_ASSERT_EQ(E_OK, DoIP_GetVehicleAnnouncement(vin, &logical));
    TEST_ASSERT_MEM(newVin, vin, 17U);

    /* 失败计数、延时 0x37、锁定 0x36。 */
    Dcm_Init();
    DoIP_Init();
    TEST_ASSERT_EQ(E_OK, Dcm_SetSecurityAttemptLimits(2U, 100UL, 200UL));
    req[0] = 0x27U;
    req[1] = 0x01U;
    Test_DcmSend(req, 2U);
    req[0] = 0x27U;
    req[1] = 0x02U;
    Test_WriteBe32(&req[2], 0x11111111UL);
    Test_DcmSend(req, 6U);
    respLen = Test_GetLastResp(resp);
    TEST_ASSERT_EQ(3U, respLen);
    TEST_ASSERT_EQ(0x35U, resp[2]);
    Test_DcmSend(req, 2U); /* 重新取种子被序列错误拒绝，改用 seed 流程 */
    req[0] = 0x27U;
    req[1] = 0x01U;
    Test_DcmSend(req, 2U);
    req[0] = 0x27U;
    req[1] = 0x02U;
    Test_WriteBe32(&req[2], 0x22222222UL);
    Test_DcmSend(req, 6U);
    respLen = Test_GetLastResp(resp);
    TEST_ASSERT_EQ(3U, respLen);
    TEST_ASSERT_EQ(0x36U, resp[2]);
    TEST_ASSERT_EQ(E_OK, Dcm_GetSecurityLockState(1U, &failed, &delay, &lock));
    TEST_ASSERT_EQ(2U, failed);
    TEST_ASSERT(delay > 0UL);
    req[0] = 0x27U;
    req[1] = 0x01U;
    Test_DcmSend(req, 2U);
    respLen = Test_GetLastResp(resp);
    TEST_ASSERT_EQ(3U, respLen);
    TEST_ASSERT_EQ(0x37U, resp[2]);
    for (i = 0U; i < 12U; ++i) {
        Dcm_MainFunction();
    }
    Test_DcmSend(req, 2U);
    respLen = Test_GetLastResp(resp);
    TEST_ASSERT_EQ(3U, respLen);
    TEST_ASSERT_EQ(0x36U, resp[2]);
    for (i = 0U; i < 24U; ++i) {
        Dcm_MainFunction();
    }
    Test_DcmSend(req, 2U);
    respLen = Test_GetLastResp(resp);
    TEST_ASSERT_EQ(6U, respLen);
    TEST_ASSERT_EQ(0x67U, resp[0]);

    /* PduR 按源所有者分发确认：无 CanTp 时 Dcm 发送失败进入 pending，
     * 确认后清除。 */
    Test_DiagInit();
    Dcm_Init();
    PduR_DeInit();
    Test_DcmSend(txData, 2U);
    TEST_ASSERT(Dcm_IsTxPending() == TRUE);
    PduR_Init();
    PduR_CanTpTxConfirmation(6U, NTFRSLT_OK);
    TEST_ASSERT(Dcm_IsTxPending() == FALSE);
}

static void test_j1939dcm_dm12_dm11_modes(void)
{
    uint8 req[8];
    uint8 frame[8];
    uint8 frameLen = 0U;
    uint8 mode = 0U;
    J1939Dcm_DeviceIdType dev;
    J1939Dcm_StatisticsType stats;
    PduInfoType info;

    TEST_BEGIN("J1939Dcm DM12 multi-frame and DM11 policy");

    Det_Init();
    J1939Dcm_Init();
    TEST_ASSERT_EQ(E_OK, J1939Dcm_SetDm11ClearMode(
                             J1939DCM_DM11_CLEAR_PREVIOUSLY_ACTIVE));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetDm11ClearMode(&mode));
    TEST_ASSERT_EQ(J1939DCM_DM11_CLEAR_PREVIOUSLY_ACTIVE, mode);
    (void)memset(&dev, 0, sizeof(dev));
    (void)memcpy(dev.Vin, "TESTVIN0000000001", 17U);
    dev.SwVersion[0] = 2U;
    dev.HwVersion[0] = 3U;
    dev.EcuId[0] = (uint8)'D';
    dev.EcuId[1] = (uint8)'C';
    dev.EcuId[2] = (uint8)'M';
    dev.EcuId[3] = (uint8)'1';
    TEST_ASSERT_EQ(E_OK, J1939Dcm_SetDeviceId(&dev));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_SetDm12MultiFrame(TRUE));
    (void)memset(req, 0, sizeof(req));
    req[0] = 0xAAU;
    req[1] = 0xDCU;
    req[2] = 0xFEU;
    req[3] = 0x00U;
    info.SduDataPtr = req;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = 8U;
    TEST_ASSERT_EQ(E_OK, J1939Dcm_RxIndication(0U, &info));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetStatistics(&stats));
    TEST_ASSERT_EQ(1UL, stats.Dm12Responses);
    TEST_ASSERT(stats.TxFrames >= 5UL);
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetLastFrame(frame, &frameLen));
    TEST_ASSERT_EQ(8U, frameLen);
    TEST_ASSERT_EQ(0x13U, frame[0]); /* EndOfMsgAck */

    /* 默认 8 字节单帧保持兼容。 */
    TEST_ASSERT_EQ(E_OK, J1939Dcm_SetDm12MultiFrame(FALSE));
    req[1] = 0xDCU;
    req[2] = 0xFEU;
    req[3] = 0x00U;
    TEST_ASSERT_EQ(E_OK, J1939Dcm_RxIndication(0U, &info));
    TEST_ASSERT_EQ(E_OK, J1939Dcm_GetLastFrame(frame, &frameLen));
    TEST_ASSERT_EQ(8U, frameLen);
    TEST_ASSERT_EQ(0x01U, frame[7]);
    TEST_ASSERT_EQ(E_NOT_OK, J1939Dcm_SetDm11ClearMode(3U));
}

static void test_dem_det_granularity(void)
{
    Det_ErrorEntryType err;
    uint32 dtc = 0UL;
    uint8 status = 0U;
    uint8 ff[4];

    TEST_BEGIN("Dem DET granularity and cached restore");

    Fee_Init();
    Ea_Init();
    MemIf_Init();
    NvM_Init();
    Det_Init();
    Dem_Init();
    FiM_Init();
    Det_Clear();
    TEST_ASSERT_EQ(E_NOT_OK, Dem_GetDTCByIndex(0x20U, &dtc, &status));
    TEST_ASSERT(Det_GetLastError(&err) == TRUE);
    TEST_ASSERT_EQ(BSW_MODULE_ID_DEM, err.ModuleId);
    TEST_ASSERT_EQ(BSW_E_PARAM_ID, err.ErrorId);
    Det_Clear();
    TEST_ASSERT_EQ(E_NOT_OK, Dem_GetFreezeFrame(0U, NULL_PTR, 4U));
    TEST_ASSERT(Det_GetLastError(&err) == TRUE);
    TEST_ASSERT_EQ(BSW_E_PARAM_POINTER, err.ErrorId);
    Det_Clear();
    TEST_ASSERT_EQ(E_NOT_OK, Dem_GetFreezeFrame(0U, ff, 2U));
    TEST_ASSERT(Det_GetLastError(&err) == TRUE);
    TEST_ASSERT_EQ(BSW_E_PARAM_LENGTH, err.ErrorId);
    Det_Clear();
    TEST_ASSERT_EQ(E_NOT_OK, Dem_ReportErrorStatus(0U, 0x7FU));
    TEST_ASSERT(Det_GetLastError(&err) == TRUE);
    TEST_ASSERT_EQ(BSW_E_PARAM_VALUE, err.ErrorId);
}

/*------------------------------------------------------------------------------
 * 网络管理栈延后项
 *----------------------------------------------------------------------------*/
static void test_nm_mapping_and_standard_wire(void)
{
    uint8 comCh = 0U;
    uint16 pduRId = 0U;
    PduIdType canIfId = 0U;
    boolean valid = TRUE;
    uint32 canId = 0UL;
    uint32 pgn = 0UL;
    uint8 prio = 0U;
    uint8 src = 0U;
    uint8 dst = 0U;
    J1939Nm_StatisticsType jstats;
    uint8 mode = 0U;
    uint8 i;
    uint8 claimData[8];
    uint64 remoteName = 0x0000000000000001ULL;

    TEST_BEGIN("CanNm/OsekNM channel map and J1939 standard wire");

    Det_Init();
    ComM_Init();
    CanNm_Init();
    TEST_ASSERT_EQ(E_OK, CanNm_GetChannelMapping(2U, &comCh, &pduRId,
                                                 &canIfId, &valid));
    TEST_ASSERT(valid == FALSE);
    TEST_ASSERT_EQ(E_NOT_OK, CanNm_SetChannelMapping(0U, 5U, 18U, 2U));
    TEST_ASSERT_EQ(E_OK, CanNm_SetChannelMapping(2U, 1U, 20U, 4U));
    TEST_ASSERT_EQ(E_OK, CanNm_GetChannelMapping(2U, &comCh, &pduRId,
                                                 &canIfId, &valid));
    TEST_ASSERT(valid == TRUE);
    TEST_ASSERT_EQ(1U, comCh);
    TEST_ASSERT_EQ(20U, pduRId);
    TEST_ASSERT_EQ(4U, canIfId);

    OsekNM_Init();
    TEST_ASSERT_EQ(E_OK, OsekNM_GetChannelMapping(3U, &comCh, &pduRId,
                                                  &canIfId, &valid));
    TEST_ASSERT(valid == FALSE);
    TEST_ASSERT_EQ(E_OK, OsekNM_SetChannelMapping(3U, 1U, 7U, 7U));
    TEST_ASSERT_EQ(E_NOT_OK, OsekNM_SetChannelMapping(1U, 9U, 2U, 2U));

    /* J1939 标准 29-bit ID/64-bit NAME 模式。 */
    J1939Nm_Init();
    TEST_ASSERT_EQ(E_OK, J1939Nm_SetWireMode(J1939NM_WIRE_STANDARD));
    TEST_ASSERT_EQ(E_OK, J1939Nm_GetWireMode(&mode));
    TEST_ASSERT_EQ(J1939NM_WIRE_STANDARD, mode);
    TEST_ASSERT_EQ(E_OK, J1939Nm_SetName(0U, 0x123456789ABCDEF0ULL));
    TEST_ASSERT_EQ(E_OK, J1939Nm_SetPreferredAddress(0U, 0x90U));
    TEST_ASSERT_EQ(E_OK, J1939Nm_StartAddressClaim(0U));
    J1939Nm_MainFunction();
    TEST_ASSERT_EQ(E_OK, J1939Nm_GetStatistics(&jstats));
    TEST_ASSERT(jstats.AddressClaims >= 1UL);
    TEST_ASSERT_EQ(E_OK, J1939Nm_BuildCanId(6U, J1939NM_PGN_ADDRESS_CLAIMED,
                                            0x90U, 0xFFU, &canId));
    TEST_ASSERT_EQ(E_OK, J1939Nm_ParseCanId(canId, &pgn, &prio, &src, &dst));
    TEST_ASSERT_EQ(J1939NM_PGN_ADDRESS_CLAIMED, pgn);
    TEST_ASSERT_EQ(6U, prio);
    TEST_ASSERT_EQ(0x90U, src);
    TEST_ASSERT_EQ(0xFFU, dst);

    /* 标准帧接收：低 NAME 争用同一地址，触发冲突换址。 */
    for (i = 0U; i < 8U; ++i) {
        claimData[i] = (uint8)(remoteName >> (8U * i));
    }
    J1939Nm_RxStandardFrame(0U, canId, claimData, 8U);
    TEST_ASSERT_EQ(J1939NM_AC_CANNOT_CLAIM,
                   J1939Nm_GetAddressClaimState(0U));
    TEST_ASSERT(J1939Nm_GetAddress(0U) != 0x90U);
}

/*------------------------------------------------------------------------------
 * 存储栈延后项
 *----------------------------------------------------------------------------*/
static void test_nvm_dataset_stats_cache(void)
{
    uint8 data[50];
    uint8 out[64];
    uint16 outLen = 0U;
    uint8 result = NVM_REQ_PENDING;
    NvM_StatisticsType stats;
    NvM_QueueInfoType qinfo;
    NvM_BlockStatusType bstatus;
    Fee_StatisticsType fstats;
    Fee_CapacityType fcap;
    Ea_StatisticsType estats;
    Ea_CapacityType ecap;
    Fls_StatisticsType flsStats;
    Fls_HalInfoType flsInfo;
    Eep_StatisticsType eepStats;
    Eep_HalInfoType eepInfo;
    uint8 blockData[8] = { 9U, 8U, 7U, 6U, 5U, 4U, 3U, 2U };
    uint8 blockOut[8];
    uint8 i;

    TEST_BEGIN("NvM dataset/commit/stat/cache and Fee/Ea/Fls/Eep health");

    for (i = 0U; i < 50U; ++i) {
        data[i] = (uint8)(i + 1U);
    }
    Fee_Init();
    Ea_Init();
    MemIf_Init();
    NvM_Init();
    TEST_ASSERT_EQ(E_OK, NvM_WriteDataset(0U, data, 50U));
    for (i = 0U; i < 120U; ++i) {
        NvM_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, NvM_GetDatasetStatus(0U, &result));
    TEST_ASSERT_EQ(NVM_REQ_OK, result);
    (void)memset(out, 0, sizeof(out));
    TEST_ASSERT_EQ(E_OK, NvM_ReadDataset(0U, out, sizeof(out), &outLen));
    TEST_ASSERT_EQ(50U, outLen);
    TEST_ASSERT_MEM(data, out, 50U);
    TEST_ASSERT_EQ(E_OK, NvM_WriteBlock(4U, blockData));
    for (i = 0U; i < 30U; ++i) {
        NvM_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, NvM_ReadBlockCached(4U, blockOut));
    TEST_ASSERT_MEM(blockData, blockOut, 8U);
    TEST_ASSERT_EQ(E_OK, NvM_GetStatistics(&stats));
    TEST_ASSERT(stats.DatasetWrites >= 1UL);
    TEST_ASSERT(stats.DatasetReads >= 1UL);
    TEST_ASSERT(stats.BlockSetCommits >= 1UL);
    TEST_ASSERT_EQ(E_OK, NvM_GetQueueInfo(&qinfo));
    TEST_ASSERT(qinfo.HighWater >= 1U);
    TEST_ASSERT_EQ(E_OK, NvM_GetBlockStatus(4U, &bstatus));
    TEST_ASSERT(bstatus.ShadowValid == TRUE);
    (void)Fls_GetStatistics(&flsStats);
    (void)Fls_Hal_GetInfo(&flsInfo);
    (void)Eep_GetStatistics(&eepStats);
    (void)Eep_Hal_GetInfo(&eepInfo);
    TEST_ASSERT_EQ(E_OK, Fee_GetStatistics(&fstats));
    TEST_ASSERT_EQ(E_OK, Fee_GetCapacity(&fcap));
    TEST_ASSERT_EQ(E_OK, Ea_GetStatistics(&estats));
    TEST_ASSERT_EQ(E_OK, Ea_GetCapacity(&ecap));
    TEST_ASSERT(fcap.BlockDataLength > 0U);
    TEST_ASSERT(ecap.InstanceCount >= 1U);
    TEST_ASSERT(flsInfo.SectorSize > 0UL);
    TEST_ASSERT(eepInfo.TotalSize > 0UL);
}

static void test_vbl_ab_signature_resume_rollback(void)
{
    uint8 image[512];
    uint8 image2[512];
    uint8 sig[VBL_SIGNATURE_SIZE];
    uint8 sigBad[VBL_SIGNATURE_SIZE];
    uint8 key[16];
    uint32 version = 0UL;
    uint32 written = 0U;
    uint32 total = 0U;
    uint32 crc1;
    uint32 crc2;
    uint8 bank = 0xFFU;
    uint16 i;

    TEST_BEGIN("Vbl A/B rollback, signature, anti-rollback and resume");

    for (i = 0U; i < 512U; ++i) {
        image[i] = (uint8)(i ^ 0x5AU);
        image2[i] = (uint8)(i ^ 0xA5U);
    }
    for (i = 0U; i < 16U; ++i) {
        key[i] = (uint8)(0x30U + i);
    }
    crc1 = Test_Crc32(image, 512U);
    crc2 = Test_Crc32(image2, 512U);
    Det_Init();
    Vbl_Init();
    TEST_ASSERT(Vbl_CheckAppValid() == FALSE);
    TEST_ASSERT_EQ(E_OK, Vbl_SetSignatureKey(key, 16U));
    Vbl_SetSignatureRequired(TRUE);
    TEST_ASSERT_EQ(E_OK, Vbl_CalculateSignature(image, 512U, sig));
    TEST_ASSERT_EQ(E_OK, Vbl_StartUpdateEx(512U, crc1, 1U, sig));
    TEST_ASSERT_EQ(E_OK, Vbl_MemoryMemDataWrite(VBL_IMAGE_START, image, 256U));
    TEST_ASSERT_EQ(E_OK, Vbl_MemoryMemDataWrite(VBL_IMAGE_START + 256U,
                                                &image[256], 256U));
    TEST_ASSERT_EQ(E_OK, Vbl_MainFunction());
    TEST_ASSERT(Vbl_CheckAppValid() == TRUE);
    TEST_ASSERT_EQ(E_OK, Vbl_GetVersion(&version));
    TEST_ASSERT_EQ(1U, version);
    TEST_ASSERT_EQ(E_OK, Vbl_GetActiveBank(&bank));
    TEST_ASSERT_EQ(0U, bank);

    /* 更新版本 2 仅写一半后模拟掉电重启：旧版本仍可启动，可续传。 */
    TEST_ASSERT_EQ(E_OK, Vbl_CalculateSignature(image2, 512U, sig));
    TEST_ASSERT_EQ(E_OK, Vbl_StartUpdateEx(512U, crc2, 2U, sig));
    TEST_ASSERT_EQ(E_OK, Vbl_MemoryMemDataWrite(VBL_IMAGE_START, image2, 256U));
    Vbl_Init();
    TEST_ASSERT(Vbl_CheckAppValid() == TRUE);
    TEST_ASSERT_EQ(E_OK, Vbl_GetVersion(&version));
    TEST_ASSERT_EQ(1U, version);
    TEST_ASSERT_EQ(E_OK, Vbl_ResumeUpdate());
    TEST_ASSERT_EQ(E_OK, Vbl_GetUpdateProgress(&written, &total));
    TEST_ASSERT_EQ(256U, written);
    TEST_ASSERT_EQ(512U, total);
    TEST_ASSERT_EQ(E_OK, Vbl_MemoryMemDataWrite(VBL_IMAGE_START + 256U,
                                                &image2[256], 256U));
    TEST_ASSERT_EQ(E_OK, Vbl_MainFunction());
    TEST_ASSERT(Vbl_CheckAppValid() == TRUE);
    TEST_ASSERT_EQ(E_OK, Vbl_GetVersion(&version));
    TEST_ASSERT_EQ(2U, version);
    TEST_ASSERT_EQ(E_OK, Vbl_GetActiveBank(&bank));
    TEST_ASSERT_EQ(1U, bank);

    /* 回退到旧版本并禁止版本降级。 */
    TEST_ASSERT_EQ(E_OK, Vbl_Rollback());
    TEST_ASSERT(Vbl_CheckAppValid() == TRUE);
    TEST_ASSERT_EQ(E_OK, Vbl_GetVersion(&version));
    TEST_ASSERT_EQ(1U, version);
    TEST_ASSERT_EQ(E_NOT_OK, Vbl_StartUpdateEx(512U, crc2, 1U, sig));
    TEST_ASSERT_EQ(E_OK, Vbl_SetMinVersion(3U));
    TEST_ASSERT_EQ(E_NOT_OK, Vbl_StartUpdateEx(512U, crc2, 2U, sig));
    TEST_ASSERT_EQ(E_OK, Vbl_SetMinVersion(0U));

    /* 签名错误镜像被拒绝，原有应用保持有效。 */
    for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
        sigBad[i] = (uint8)(sig[i] ^ 0xFFU);
    }
    TEST_ASSERT_EQ(E_OK, Vbl_StartUpdateEx(512U, crc2, 2U, sigBad));
    TEST_ASSERT_EQ(E_OK, Vbl_MemoryMemDataWrite(VBL_IMAGE_START, image2, 256U));
    TEST_ASSERT_EQ(E_OK, Vbl_MemoryMemDataWrite(VBL_IMAGE_START + 256U,
                                                &image2[256], 256U));
    TEST_ASSERT_EQ(E_NOT_OK, Vbl_MainFunction());
    TEST_ASSERT(Vbl_CheckAppValid() == TRUE);
    TEST_ASSERT_EQ(E_OK, Vbl_GetVersion(&version));
    TEST_ASSERT_EQ(1U, version);
}

/*------------------------------------------------------------------------------
 * 通信栈延后项
 *----------------------------------------------------------------------------*/
static void test_tcpip_multi_conn_ipv6(void)
{
    TcpIp_SockIdType listener;
    TcpIp_SockIdType c1;
    TcpIp_SockIdType c2;
    TcpIp_SockIdType accepted = TCPIP_INVALID_SOCKET;
    TcpIp_SockAddrType addr;
    TcpIp_SockAddrType peer;
    TcpIp_SockIdType u6a;
    TcpIp_SockIdType u6b;
    TcpIp_SockAddrType a6;
    uint8 state = 0U;
    uint8 data[8] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U };
    uint8 rx[16];
    uint16 received = 0U;
    uint8 i;
    static const uint8 loop6[16] = { 0U, 0U, 0U, 0U, 0U, 0U, 0U, 0U,
                                     0U, 0U, 0U, 0U, 0U, 0U, 0U, 1U };
    static const uint8 local6[16] = { 0xFD, 0U, 0U, 0U, 0U, 0U, 0U, 0U,
                                      0U, 0U, 0U, 0U, 0U, 0U, 0U, 0x10U };

    TEST_BEGIN("TcpIp multi-client accept/IPv6 UDP and NDP");

    Det_Init();
    TcpIp_Init();
    listener = TcpIp_Socket(TCPIP_SOCK_TCP, TCPIP_AF_INET);
    c1 = TcpIp_Socket(TCPIP_SOCK_TCP, TCPIP_AF_INET);
    c2 = TcpIp_Socket(TCPIP_SOCK_TCP, TCPIP_AF_INET);
    (void)memset(&addr, 0, sizeof(addr));
    addr.addr = TCPIP_LOCAL_IP;
    addr.port = 7000U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Bind(listener, &addr));
    TEST_ASSERT_EQ(E_OK, TcpIp_TcpListenEx(listener, 4U));
    addr.port = 7001U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Bind(c1, &addr));
    addr.port = 7002U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Bind(c2, &addr));
    peer.addr = TCPIP_LOCAL_IP;
    peer.port = 7000U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Connect(c1, &peer));
    TEST_ASSERT_EQ(E_OK, TcpIp_Connect(c2, &peer));
    for (i = 0U; i < 8U; ++i) {
        TcpIp_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, TcpIp_GetSocketState(listener, &state));
    TEST_ASSERT_EQ(TCPIP_SOCKET_STATE_ESTABLISHED, state);
    TEST_ASSERT_EQ(E_OK, TcpIp_GetSocketState(c2, &state));
    TEST_ASSERT_EQ(TCPIP_SOCKET_STATE_ESTABLISHED, state);
    TEST_ASSERT_EQ(E_OK, TcpIp_TcpAccept(listener, &accepted, &peer));
    TEST_ASSERT(accepted != TCPIP_INVALID_SOCKET);
    TEST_ASSERT_EQ(7002U, peer.port);
    TEST_ASSERT_EQ(E_OK, TcpIp_Send(c2, data, 8U));
    for (i = 0U; i < 4U; ++i) {
        TcpIp_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, TcpIp_ReceiveFrom(accepted, rx, sizeof(rx),
                                           &received, &peer));
    TEST_ASSERT_EQ(8U, received);
    TEST_ASSERT_MEM(data, rx, 8U);
    TEST_ASSERT_EQ(E_OK, TcpIp_TcpClose(c2));
    TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(c1));
    TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(listener));

    /* IPv6 UDP 回环与 TCP 回环（双栈共享 API）。 */
    TEST_ASSERT_EQ(E_OK, TcpIp_SetLocalIpv6Config(local6, 64U));
    u6a = TcpIp_Socket(TCPIP_SOCK_UDP, TCPIP_AF_INET6);
    u6b = TcpIp_Socket(TCPIP_SOCK_UDP, TCPIP_AF_INET6);
    TEST_ASSERT(u6a != TCPIP_INVALID_SOCKET);
    TEST_ASSERT(u6b != TCPIP_INVALID_SOCKET);
    (void)memset(&a6, 0, sizeof(a6));
    (void)memcpy(a6.addr6, local6, 16U);
    a6.port = 8100U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Bind(u6a, &a6));
    (void)memcpy(a6.addr6, loop6, 16U);
    a6.port = 8101U;
    TEST_ASSERT_EQ(E_OK, TcpIp_Bind(u6b, &a6));
    (void)memset(&a6, 0, sizeof(a6));
    (void)memcpy(a6.addr6, loop6, 16U);
    a6.port = 8101U;
    TEST_ASSERT_EQ(E_OK, TcpIp_SendTo(u6a, data, 4U, &a6));
    TEST_ASSERT_EQ(E_OK, TcpIp_ReceiveFrom(u6b, rx, sizeof(rx), &received,
                                           &a6));
    TEST_ASSERT_EQ(4U, received);
    TEST_ASSERT_MEM(data, rx, 4U);
    TEST_ASSERT_MEM(local6, a6.addr6, 16U);
    TEST_ASSERT_EQ(E_OK, TcpIp_AddStaticNdpEntry(loop6, data));
    TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(u6a));
    TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(u6b));

    /* IPv6 TCP 回环：监听/连接/数据。 */
    {
        TcpIp_SockIdType ts = TcpIp_Socket(TCPIP_SOCK_TCP, TCPIP_AF_INET6);
        TcpIp_SockIdType tc = TcpIp_Socket(TCPIP_SOCK_TCP, TCPIP_AF_INET6);
        TcpIp_SockAddrType a;

        (void)memset(&a, 0, sizeof(a));
        (void)memcpy(a.addr6, loop6, 16U);
        a.port = 8200U;
        TEST_ASSERT_EQ(E_OK, TcpIp_Bind(ts, &a));
        TEST_ASSERT_EQ(E_OK, TcpIp_TcpListen(ts));
        (void)memset(&a, 0, sizeof(a));
        (void)memcpy(a.addr6, loop6, 16U);
        a.port = 8201U;
        TEST_ASSERT_EQ(E_OK, TcpIp_Bind(tc, &a));
        (void)memcpy(a.addr6, loop6, 16U);
        a.port = 8200U;
        TEST_ASSERT_EQ(E_OK, TcpIp_Connect(tc, &a));
        for (i = 0U; i < 6U; ++i) {
            TcpIp_MainFunction();
        }
        TEST_ASSERT_EQ(E_OK, TcpIp_GetSocketState(tc, &state));
        TEST_ASSERT_EQ(TCPIP_SOCKET_STATE_ESTABLISHED, state);
        TEST_ASSERT_EQ(E_OK, TcpIp_Send(tc, data, 4U));
        for (i = 0U; i < 4U; ++i) {
            TcpIp_MainFunction();
        }
        TEST_ASSERT_EQ(E_OK, TcpIp_ReceiveFrom(ts, rx, sizeof(rx), &received,
                                               &peer));
        TEST_ASSERT_EQ(4U, received);
        TEST_ASSERT_MEM(data, rx, 4U);
        TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(tc));
        TEST_ASSERT_EQ(E_OK, TcpIp_CloseSocket(ts));
    }
}

static void test_doip_stream_tls_long(void)
{
    uint8 frame[DOIP_MAX_FRAME];
    uint8 payload[DOIP_MAX_PAYLOAD];
    uint8 resp[DOIP_MAX_FRAME];
    uint8 clientRandom[16];
    uint8 hello[128];
    uint8 keyEx[64];
    uint8 serverFlight[192];
    uint8 tlsRecord[DOIP_TLS_MAX_RECORD];
    uint16 frameLen;
    uint16 helloLen = 0U;
    uint16 keyExLen = 0U;
    uint16 flightLen = 0U;
    uint16 recordLen = 0U;
    uint16 len = 0U;
    uint8 connState = 0U;
    uint8 tlsState = 0U;
    DoIP_TlsProfileType profile;
    DoIP_StatisticsType stats;
    uint8 i;

    TEST_BEGIN("DoIP TCP stream/TLS handshake/encrypted diag/long frame");

    Det_Init();
    DoIP_Init();
    DoIP_TcpConnState(0U, TRUE);

    /* 路由激活报文拆成多段 TCP 字节流 + 粘连帧。 */
    Test_WriteBe16(&payload[0], DOIP_LOGICAL_ADDRESS_TESTER);
    payload[2] = 0U;
    payload[3] = 0U;
    payload[4] = 0U;
    payload[5] = 0U;
    frameLen = Test_BuildDoIpFrame(frame, DOIP_PT_ROUTING_ACTIVATION_REQUEST,
                                   payload, 7U);
    for (i = 0U; i < frameLen; i = (uint16)(i + 3U)) {
        uint16 chunk = (uint16)(frameLen - i);

        if (chunk > 3U) {
            chunk = 3U;
        }
        DoIP_TcpRxIndication(0U, &frame[i], chunk);
    }
    TEST_ASSERT_EQ(E_OK, DoIP_GetConnectionState(0U,
                                                 (DoIP_ConnectionStateType *)&connState));
    TEST_ASSERT_EQ(DOIP_CONNECTION_STATE_ACTIVE, connState);
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&stats));
    TEST_ASSERT_EQ(1UL, stats.RoutingActivations);
    TEST_ASSERT_EQ(1UL, stats.StreamFrames);

    /* TLS：加载运行配置后启用，握手前路由激活被拒绝。 */
    (void)memset(&profile, 0, sizeof(profile));
    profile.ServerCertLen = 8U;
    (void)memcpy(profile.ServerCert, "SRVCERT1", 8U);
    profile.ClientCertLen = 8U;
    (void)memcpy(profile.ClientCert, "CLICERT1", 8U);
    profile.PskLen = 16U;
    (void)memcpy(profile.Psk, "0123456789ABCDEF", 16U);
    profile.RequireClientCert = TRUE;
    DoIP_Init();
    TEST_ASSERT_EQ(E_NOT_OK, DoIP_EnableTls(TRUE));
    TEST_ASSERT_EQ(E_OK, DoIP_TlsSetProfile(&profile));
    TEST_ASSERT_EQ(E_OK, DoIP_EnableTls(TRUE));
    DoIP_TcpConnState(0U, TRUE);
    TEST_ASSERT_EQ(E_OK, DoIP_TlsGetState(0U, &tlsState));
    TEST_ASSERT_EQ(DOIP_TLS_STATE_WAIT_CLIENT_HELLO, tlsState);

    for (i = 0U; i < 16U; ++i) {
        clientRandom[i] = (uint8)(0x10U + i);
    }
    TEST_ASSERT_EQ(E_OK, DoIP_TlsBuildClientHello(
                             hello, (uint16)sizeof(hello), &helloLen,
                             clientRandom, profile.ClientCert, 8U));
    DoIP_TcpRxIndication(0U, hello, helloLen);
    TEST_ASSERT_EQ(E_OK, DoIP_TlsGetState(0U, &tlsState));
    TEST_ASSERT_EQ(DOIP_TLS_STATE_WAIT_CLIENT_KEY, tlsState);
    TEST_ASSERT_EQ(E_OK, DoIP_TlsGetLastHandshake(
                             serverFlight, (uint16)sizeof(serverFlight),
                             &flightLen));
    TEST_ASSERT(flightLen > 40U);
    TEST_ASSERT_EQ(0x16U, serverFlight[0]);
    TEST_ASSERT_EQ(0x02U, serverFlight[5]); /* ServerHello */
    TEST_ASSERT_EQ(E_OK, DoIP_TlsBuildClientKeyExchange(
                             keyEx, (uint16)sizeof(keyEx), &keyExLen,
                             clientRandom, &serverFlight[11], profile.Psk,
                             profile.PskLen));
    DoIP_TcpRxIndication(0U, keyEx, keyExLen);
    TEST_ASSERT_EQ(E_OK, DoIP_TlsGetState(0U, &tlsState));
    TEST_ASSERT_EQ(DOIP_TLS_STATE_ESTABLISHED, tlsState);
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&stats));
    TEST_ASSERT_EQ(1UL, stats.TlsHandshakes);

    /* 加密应用数据记录：RoutingActivation 与 TesterPresent 诊断请求。 */
    Test_WriteBe16(&payload[0], DOIP_LOGICAL_ADDRESS_TESTER);
    payload[2] = 0U;
    payload[3] = 0U;
    payload[4] = 0U;
    payload[5] = 0U;
    frameLen = Test_BuildDoIpFrame(frame, DOIP_PT_ROUTING_ACTIVATION_REQUEST,
                                   payload, 7U);
    TEST_ASSERT_EQ(E_OK, DoIP_TlsBuildApplicationRecord(
                             0U, 0UL, frame, frameLen, tlsRecord,
                             (uint16)sizeof(tlsRecord), &recordLen));
    TEST_ASSERT_EQ(0x17U, tlsRecord[0]);
    DoIP_TcpRxIndication(0U, tlsRecord, recordLen);
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&stats));
    TEST_ASSERT(stats.TlsRecordsDecrypted >= 1UL);
    TEST_ASSERT(stats.RoutingActivations >= 1UL);

    /* 大 DoIP 帧（1000+ 字节）短帧分割流式接收。 */
    {
        uint16 k;
        uint16 j;

        Test_WriteBe16(&payload[0], DOIP_LOGICAL_ADDRESS_TESTER);
        Test_WriteBe16(&payload[2], DOIP_LOGICAL_ADDRESS_ENTITY);
        for (k = 4U; k < (uint16)sizeof(payload); ++k) {
            payload[k] = (uint8)(k & 0xFFU);
        }
        frameLen = Test_BuildDoIpFrame(frame, DOIP_PT_DIAGNOSTIC_MESSAGE,
                                       payload, 1004U);
        for (j = 0U; j < frameLen; j = (uint16)(j + 100U)) {
            uint16 chunk = (uint16)(frameLen - j);

            if (chunk > 100U) {
                chunk = 100U;
            }
            DoIP_TcpRxIndication(0U, &frame[j], chunk);
        }
    }

    /* 大诊断响应提交：Dcm 1024 字节待处理响应经 DoIP 发送。 */
    {
        uint8 big[1024];
        PduInfoType bigInfo;
        uint16 k;

        Dcm_Init();
        for (k = 0U; k < (uint16)sizeof(big); ++k) {
            big[k] = (uint8)k;
        }
        {
            uint8 shortReq[2] = { 0x3EU, 0x00U };

            bigInfo.SduDataPtr = shortReq;
            bigInfo.SduMetaDataPtr = NULL_PTR;
            bigInfo.SduLength = 2U;
            Dcm_RxIndication((PduIdType)(DOIP_DCM_RX_PDU_BASE),
                             &bigInfo);
        }
        TEST_ASSERT_EQ(E_OK, Dcm_RequestPending(0x3EU));
        Dcm_CompletePending(big, (uint16)sizeof(big));
        TEST_ASSERT_EQ(E_OK, Dcm_GetLastResponse(resp, &len));
        TEST_ASSERT_EQ(1024U, len);
        TEST_ASSERT_EQ(E_OK, DoIP_TlsGetLastTxRecord(
                                 tlsRecord, (uint16)sizeof(tlsRecord),
                                 &recordLen));
        TEST_ASSERT_EQ(0x17U, tlsRecord[0]);
    }
    TEST_ASSERT_EQ(E_OK, DoIP_GetStatistics(&stats));
    TEST_ASSERT(stats.TlsRecordsEncrypted >= 1UL);
}

static Std_ReturnType Test_SomeIpTpHandler(
    const SomeIp_MessageHeaderType *header, const uint8 *requestPayload,
    uint16 requestLen, uint8 *responsePayload, uint16 responseCapacity,
    uint16 *responseLen)
{
    uint16 i;

    (void)header;
    if (requestLen > responseCapacity) {
        return E_NOT_OK;
    }
    for (i = 0U; i < requestLen; ++i) {
        responsePayload[i] = requestPayload[requestLen - 1U - i];
    }
    *responseLen = requestLen;
    return E_OK;
}

static uint16 Test_BuildSomeIpTpSegment(uint8 *out, uint16 serviceId,
                                        uint16 methodId, uint16 clientId,
                                        uint16 sessionId, uint32 offset,
                                        boolean more, const uint8 *data,
                                        uint16 len)
{
    Test_WriteBe16(&out[0], serviceId);
    Test_WriteBe16(&out[2], methodId);
    Test_WriteBe32(&out[4], 8UL + 4UL + (uint32)len);
    Test_WriteBe16(&out[8], clientId);
    Test_WriteBe16(&out[10], sessionId);
    out[12] = SOMEIP_PROTOCOL_VERSION;
    out[13] = SOMEIP_INTERFACE_VERSION;
    out[14] = (uint8)(SOMEIP_MSG_REQUEST | SOMEIP_MSG_TP_FLAG);
    out[15] = SOMEIP_RET_OK;
    Test_WriteBe32(&out[16], ((offset / 16U) << 4U) |
                             ((more != FALSE) ? 1UL : 0UL));
    (void)memcpy(&out[20], data, (size_t)len);
    return (uint16)(20U + len);
}

static void test_someip_tp_reassembly(void)
{
    uint8 req[160];
    uint8 seg[96];
    uint16 segLen;
    PduInfoType info;
    SomeIp_StatisticsType stats;
    Std_ReturnType stat = E_OK;
    uint8 i;

    TEST_BEGIN("SomeIp TP segmentation/reassembly/timeout");

    for (i = 0U; i < (uint8)sizeof(req); ++i) {
        req[i] = (uint8)(i + 1U);
    }
    Det_Init();
    SomeIp_Init();
    TEST_ASSERT_EQ(E_OK, SomeIp_RegisterMethodConfig(
                             0x1234U, 0x0001U, SOMEIP_MSG_REQUEST,
                             SOMEIP_PDU_ID));
    TEST_ASSERT_EQ(E_OK, SomeIp_RegisterMethodHandler(
                             0x1234U, 0x0001U, Test_SomeIpTpHandler));
    stat = SomeIp_SendTpMessage(0x1234U, 0x0001U, SOMEIP_MSG_REQUEST, req,
                                128U, 0x0010U, 0x0020U);
    TEST_ASSERT_EQ(E_OK, stat);
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&stats));
    TEST_ASSERT(stats.TpSegmentsSent >= 2UL);

    /* 接收分片：3 段（64 + 64 + 32，16 字节对齐偏移）。 */
    segLen = Test_BuildSomeIpTpSegment(seg, 0x1234U, 0x0001U, 0x0030U,
                                       0x0040U, 0U, TRUE, &req[0], 64U);
    info.SduDataPtr = seg;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = segLen;
    TEST_ASSERT_EQ(E_OK, SomeIp_RxIndication(SOMEIP_PDU_ID, &info));
    segLen = Test_BuildSomeIpTpSegment(seg, 0x1234U, 0x0001U, 0x0030U,
                                       0x0040U, 64U, TRUE, &req[64], 64U);
    info.SduLength = segLen;
    TEST_ASSERT_EQ(E_OK, SomeIp_RxIndication(SOMEIP_PDU_ID, &info));
    segLen = Test_BuildSomeIpTpSegment(seg, 0x1234U, 0x0001U, 0x0030U,
                                       0x0040U, 128U, FALSE, &req[128], 32U);
    info.SduLength = segLen;
    TEST_ASSERT_EQ(E_OK, SomeIp_RxIndication(SOMEIP_PDU_ID, &info));
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&stats));
    TEST_ASSERT_EQ(1UL, stats.TpReassemblies);
    TEST_ASSERT_EQ(3UL, stats.TpSegmentsReceived);
    TEST_ASSERT_EQ(1UL, stats.RequestsHandled);

    /* 不完整分片超时清理。 */
    segLen = Test_BuildSomeIpTpSegment(seg, 0x1234U, 0x0001U, 0x0031U,
                                       0x0041U, 0U, TRUE, &req[0], 16U);
    info.SduLength = segLen;
    TEST_ASSERT_EQ(E_OK, SomeIp_RxIndication(SOMEIP_PDU_ID, &info));
    for (i = 0U; i < 105U; ++i) {
        SomeIp_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, SomeIp_GetStatistics(&stats));
    TEST_ASSERT(stats.TpTimeouts >= 1UL);
}

static void test_dds_rtps_discovery_reliable(void)
{
    Dds_QosType qos;
    Dds_EntityIdType writer = 0U;
    Dds_EntityIdType reader = 0U;
    uint8 sample[4] = { 0x11U, 0x22U, 0x33U, 0x44U };
    uint8 out[8];
    uint16 outLen = 0U;
    uint32 seq = 0U;
    uint8 prefix[12] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U };
    uint8 remotePrefix[12] = { 0x21U, 0x22U, 0x23U, 0x24U, 0x25U,
                               0x26U, 0x27U, 0x28U, 0x29U, 0x2AU,
                               0x2BU, 0x2CU };
    uint8 frame[160];
    uint8 dataFrame[160];
    uint16 written = 0U;
    Dds_RtpsParticipantType part;
    Dds_StatisticsType stats;

    TEST_BEGIN("DDS RTPS SPDP/SEDP/DATA/heartbeat/ACKNACK");

    Det_Init();
    Dds_Init();
    qos.reliability = DDS_RELIABILITY_RELIABLE;
    qos.historyDepth = 4U;
    qos.deadlineMs = 0UL;
    qos.livelinessLeaseMs = 0UL;
    qos.durable = FALSE;
    TEST_ASSERT_EQ(E_OK, Dds_RegisterTopic(0U, "VehicleSpeed", &qos));
    TEST_ASSERT_EQ(E_OK, Dds_CreateDataWriter(0U, &qos, &writer));
    TEST_ASSERT_EQ(E_OK, Dds_CreateDataReader(0U, &qos, &reader));
    TEST_ASSERT_EQ(E_OK, Dds_RtpsSetLocalParticipant(
                             prefix, TCPIP_LOCAL_IP, 7400U));
    TEST_ASSERT_EQ(E_OK, Dds_RtpsAnnounce());
    TEST_ASSERT_EQ(E_OK, Dds_GetStatistics(&stats));
    TEST_ASSERT(stats.DiscoveryAnnouncements >= 1UL);

    /* 远端 SPDP 公告帧。 */
    (void)memset(frame, 0, sizeof(frame));
    (void)memcpy(frame, "RTPS", 4U);
    frame[4] = 2U;
    frame[5] = 3U;
    (void)memcpy(&frame[8], prefix, 12U);
    frame[20] = 0x01U;
    Test_WriteBe16(&frame[22], 18U);
    (void)memcpy(&frame[24], remotePrefix, 12U);
    Test_WriteBe16(&frame[36], 7400U);
    Test_WriteBe32(&frame[38], TCPIP_IPV4(192U, 168U, 1U, 50U));
    TEST_ASSERT_EQ(E_OK, Dds_RtpsRxIndication(
                             frame, 42U, TCPIP_IPV4(192U, 168U, 1U, 50U),
                             7400U));
    TEST_ASSERT_EQ(E_OK, Dds_GetRemoteParticipant(0U, &part));
    TEST_ASSERT_MEM(remotePrefix, part.GuidPrefix, 12U);
    TEST_ASSERT_EQ(E_OK, Dds_GetStatistics(&stats));
    TEST_ASSERT_EQ(1UL, stats.RemoteParticipants);

    /* 远端 SEDP Writer 公告。 */
    (void)memset(frame, 0, sizeof(frame));
    (void)memcpy(frame, "RTPS", 4U);
    frame[4] = 2U;
    frame[5] = 3U;
    (void)memcpy(&frame[8], prefix, 12U);
    frame[20] = 0x02U;
    Test_WriteBe16(&frame[22], 17U);
    (void)memcpy(&frame[24], remotePrefix, 12U);
    frame[36] = 1U;
    Test_WriteBe16(&frame[37], 0U);
    frame[39] = 0U;
    frame[40] = 1U;
    TEST_ASSERT_EQ(E_OK, Dds_RtpsRxIndication(frame, 41U,
                                              TCPIP_IPV4(192U, 168U, 1U, 50U),
                                              7400U));
    TEST_ASSERT_EQ(E_OK, Dds_GetStatistics(&stats));
    TEST_ASSERT(stats.MatchedWriters >= 1UL);

    /* 远端可靠 DATA 注入本地 Reader 历史队列。 */
    TEST_ASSERT_EQ(E_OK, Dds_SerializeRtpsData(dataFrame,
                                               (uint16)sizeof(dataFrame),
                                               &written, (uint8)reader,
                                               (uint8)writer, 7UL, sample,
                                               4U));
    TEST_ASSERT_EQ(E_OK, Dds_RtpsRxIndication(
                             dataFrame, written,
                             TCPIP_IPV4(192U, 168U, 1U, 50U), 7400U));
    TEST_ASSERT_EQ(E_OK, Dds_Take(reader, out, sizeof(out), &outLen, &seq));
    TEST_ASSERT_EQ(4U, outLen);
    TEST_ASSERT_EQ(7UL, seq);
    TEST_ASSERT_MEM(sample, out, 4U);

    /* 本地可靠写 + ACKNACK 触发重传 + HEARTBEAT 发送。 */
    TEST_ASSERT_EQ(E_OK, Dds_Write(writer, sample, 4U));
    TEST_ASSERT_EQ(E_OK, Dds_RtpsSendHeartbeat((uint8)writer, 1UL, 1UL));
    (void)memset(frame, 0, sizeof(frame));
    (void)memcpy(frame, "RTPS", 4U);
    frame[4] = 2U;
    frame[5] = 3U;
    (void)memcpy(&frame[8], prefix, 12U);
    frame[20] = 0x08U;
    Test_WriteBe16(&frame[22], 10U);
    frame[24] = 0U;
    frame[25] = (uint8)writer;
    Test_WriteBe32(&frame[26], 1UL);
    Test_WriteBe32(&frame[30], 1UL);
    TEST_ASSERT_EQ(E_OK, Dds_RtpsRxIndication(frame, 34U,
                                              TCPIP_IPV4(192U, 168U, 1U, 50U),
                                              7400U));
    TEST_ASSERT_EQ(E_OK, Dds_GetStatistics(&stats));
    TEST_ASSERT(stats.HeartbeatsSent >= 1UL);
    TEST_ASSERT(stats.AckNacksReceived >= 1UL);
    TEST_ASSERT(stats.Retransmissions >= 1UL);
}

static void test_ethtsyn_gptp_pdelay_bmca(void)
{
    uint8 frame[ETHTSYN_HEADER_LENGTH + ETHTSYN_GPTP_LENGTH];
    uint8 payload[ETHTSYN_GPTP_LENGTH];
    PduInfoType info;
    EthTSyn_StatisticsType stats;
    EthTSyn_RoleType role = ETHTSYN_ROLE_MASTER;
    sint32 delay = 0;
    sint32 drift = 0;
    uint8 remoteId[8] = { 0x02U, 0U, 0U, 0U, 0U, 0U, 0U, 0x09U };
    uint8 i;

    TEST_BEGIN("EthTSyn gPTP extended frames/PDelay/BMCA/drift");

    Det_Init();
    EthIf_Init();
    EthTSyn_Init();
    TEST_ASSERT_EQ(E_OK, EthTSyn_SetPriority(128U, 128U));
    TEST_ASSERT_EQ(E_OK, EthTSyn_SetClockIdentity(remoteId));
    TEST_ASSERT_EQ(E_OK, EthTSyn_RunBmca(remoteId, 250U, 250U, &role));
    TEST_ASSERT_EQ(ETHTSYN_ROLE_MASTER, role);
    remoteId[7] = 0x05U;
    TEST_ASSERT_EQ(E_OK, EthTSyn_RunBmca(remoteId, 100U, 100U, &role));
    TEST_ASSERT_EQ(ETHTSYN_ROLE_SLAVE, role);

    /* 构造完整 gPTP 帧：0x88F7 + PDelay_Req (0x02)。 */
    (void)memset(frame, 0, sizeof(frame));
    frame[12] = 0x88U;
    frame[13] = 0xF7U;
    (void)memset(payload, 0, sizeof(payload));
    payload[0] = 0x02U;
    Test_WriteBe16(&payload[2], 11U);
    (void)memcpy(&frame[ETHTSYN_HEADER_LENGTH], payload,
                 (size_t)ETHTSYN_GPTP_LENGTH);
    info.SduDataPtr = frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)sizeof(frame);
    EthTSyn_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, EthTSyn_GetStatistics(&stats));
    TEST_ASSERT(stats.PdelayRespSent >= 2UL);
    TEST_ASSERT(stats.BmcaSwitches >= 1UL);

    /* 主动 Pdelay 测量并注入 Follow_Up 计算对端延迟。 */
    TEST_ASSERT_EQ(E_OK, EthTSyn_SendPdelayReq());
    (void)memset(payload, 0, sizeof(payload));
    payload[0] = 0x0AU; /* PDelay_Resp_Follow_Up */
    Test_WriteBe16(&payload[2], 11U);
    (void)memset(&frame[ETHTSYN_HEADER_LENGTH], 0,
                 (size_t)ETHTSYN_GPTP_LENGTH);
    (void)memcpy(&frame[ETHTSYN_HEADER_LENGTH], payload,
                 (size_t)ETHTSYN_GPTP_LENGTH);
    EthTSyn_RxIndication(0U, &info);
    TEST_ASSERT_EQ(E_OK, EthTSyn_GetPeerDelay(&delay));
    TEST_ASSERT_EQ(E_OK, EthTSyn_GetStatistics(&stats));
    TEST_ASSERT(stats.PdelayMeasured >= 1UL);

    /* 扩展 Follow_Up 同步：偏移与漂移更新。 */
    (void)memset(payload, 0, sizeof(payload));
    payload[0] = 0x08U;
    Test_WriteBe16(&payload[2], 12U);
    payload[12] = 0U;
    payload[13] = 0U;
    payload[14] = 0U;
    payload[15] = 0U;
    payload[16] = 0U;
    payload[17] = 1U; /* 1 秒 */
    Test_WriteBe32(&payload[18], 0U);
    payload[34] = 100U;
    payload[35] = 100U;
    (void)memcpy(&payload[36], remoteId, 8U);
    (void)memset(frame, 0, sizeof(frame));
    frame[12] = 0x88U;
    frame[13] = 0xF7U;
    (void)memcpy(&frame[ETHTSYN_HEADER_LENGTH], payload,
                 (size_t)ETHTSYN_GPTP_LENGTH);
    EthTSyn_RxIndication(0U, &info);
    TEST_ASSERT(EthTSyn_IsSynchronized() == TRUE);
    TEST_ASSERT_EQ(E_OK, EthTSyn_GetDriftCorrection(&drift));
    TEST_ASSERT_EQ(E_OK, EthTSyn_GetStatistics(&stats));
    TEST_ASSERT(stats.DriftUpdates >= 1UL);
    for (i = 0U; i < 200U; ++i) {
        EthTSyn_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, EthTSyn_GetStatistics(&stats));
}

static void test_hal_contracts(void)
{
    TEST_BEGIN("HAL hooks and storage driver info");

    Det_Init();
    Fls_Init();
    Eep_Init();
    TEST_ASSERT_EQ(E_OK, Fls_Hal_GetInfo(&(Fls_HalInfoType){ 0 }));
    TEST_ASSERT_EQ(E_OK, Eep_Hal_GetInfo(&(Eep_HalInfoType){ 0 }));
    TEST_ASSERT_EQ(E_OK, Fee_GetCapacity(&(Fee_CapacityType){ 0 }));
    TEST_ASSERT_EQ(E_OK, Ea_GetCapacity(&(Ea_CapacityType){ 0 }));
}

void run_deferred_items_tests(void)
{
    test_dlt_format_header_det();
    test_dcm_vin_security_confirm();
    test_j1939dcm_dm12_dm11_modes();
    test_dem_det_granularity();
    test_nm_mapping_and_standard_wire();
    test_nvm_dataset_stats_cache();
    test_vbl_ab_signature_resume_rollback();
    test_tcpip_multi_conn_ipv6();
    test_doip_stream_tls_long();
    test_someip_tp_reassembly();
    test_dds_rtps_discovery_reliable();
    test_ethtsyn_gptp_pdelay_bmca();
    test_hal_contracts();
}
