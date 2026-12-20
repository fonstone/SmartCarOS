/**
 * @file    test_cal_stack.c
 * @brief   标定与监控栈主机测试：Xcp（会话/安全/传输/DAQ/PGM）与 Scm（监控/持久化/XCP 映射）。
 */

#include <string.h>

#include "test_framework.h"

#include "Xcp.h"
#include "Scm.h"
#include "Det.h"
#include "Dlt.h"
#include "Dem.h"

/*==============================================================================
 * XCP 发送捕获桩（覆盖 Xcp.c 中弱符号）
 *============================================================================*/
static uint8 g_xcpTx[XCP_MAX_FRAME_LEN];
static uint16 g_xcpTxLen;
static uint32 g_xcpTxCount;
static Std_ReturnType g_xcpTxResult = E_OK;

Std_ReturnType Xcp_Hal_Transmit(PduIdType txPduId,
                                const PduInfoType *pduInfoPtr)
{
    uint16 i;

    (void)txPduId;
    if ((pduInfoPtr == NULL_PTR) || (pduInfoPtr->SduDataPtr == NULL_PTR) ||
        (pduInfoPtr->SduLength > sizeof(g_xcpTx))) {
        return E_NOT_OK;
    }
    for (i = 0U; i < (uint16)pduInfoPtr->SduLength; ++i) {
        g_xcpTx[i] = pduInfoPtr->SduDataPtr[i];
    }
    g_xcpTxLen = (uint16)pduInfoPtr->SduLength;
    ++g_xcpTxCount;
    return g_xcpTxResult;
}

static uint32 ReadU32Le(const uint8 *src)
{
    return ((uint32)src[0]) |
           ((uint32)src[1] << 8U) |
           ((uint32)src[2] << 16U) |
           ((uint32)src[3] << 24U);
}

static void WriteU32Le(uint8 *dst, uint32 value)
{
    dst[0] = (uint8)(value & 0xFFU);
    dst[1] = (uint8)((value >> 8U) & 0xFFU);
    dst[2] = (uint8)((value >> 16U) & 0xFFU);
    dst[3] = (uint8)((value >> 24U) & 0xFFU);
}

static uint32 Crc32Update(uint32 crc, uint8 byte)
{
    uint8 i;

    crc ^= (uint32)byte;
    for (i = 0U; i < 8U; ++i) {
        if ((crc & 0x01UL) != 0UL) {
            crc = (uint32)((crc >> 1U) ^ 0xEDB88320UL);
        } else {
            crc = (uint32)(crc >> 1U);
        }
    }
    return crc;
}

static uint32 Crc32Calc(const uint8 *data, uint32 length)
{
    uint32 crc = 0xFFFFFFFFUL;
    uint32 i;

    for (i = 0U; i < length; ++i) {
        crc = Crc32Update(crc, data[i]);
    }
    return (uint32)(crc ^ 0xFFFFFFFFUL);
}

static void XcpSendRaw(const uint8 *cmd, uint16 cmdLen)
{
    static uint8 frame[XCP_MAX_FRAME_LEN];
    PduInfoType pdu;
    uint16 i;

    frame[0] = XCP_PID_COMMAND;
    for (i = 0U; i < cmdLen; ++i) {
        frame[1U + i] = cmd[i];
    }
    pdu.SduDataPtr = frame;
    pdu.SduMetaDataPtr = NULL_PTR;
    pdu.SduLength = (PduLengthType)(cmdLen + 1U);
    Xcp_RxIndication(0U, &pdu);
}

static boolean XcpRespPos(void)
{
    return ((g_xcpTxLen >= 1U) && (g_xcpTx[0] == XCP_PID_RESPONSE)) ? TRUE
                                                                   : FALSE;
}

static boolean XcpRespErr(uint8 errorCode)
{
    return ((g_xcpTxLen == 3U) && (g_xcpTx[0] == XCP_PID_ERROR) &&
            (g_xcpTx[1] == XCP_ERR_NEGATIVE) &&
            (g_xcpTx[2] == errorCode)) ? TRUE : FALSE;
}

static boolean XcpGetSeed(uint8 resource, uint32 *seed)
{
    uint8 cmd[3];
    boolean ok;

    cmd[0] = XCP_CMD_GET_SEED;
    cmd[1] = 0U;
    cmd[2] = resource;
    XcpSendRaw(cmd, 3U);
    ok = ((XcpRespPos() == TRUE) && (g_xcpTxLen == 6U)) ? TRUE : FALSE;
    if (ok == TRUE) {
        *seed = ReadU32Le(&g_xcpTx[2]);
    }
    return ok;
}

static uint32 XcpKeyFromSeed(uint32 seed)
{
    return (uint32)((seed * 1103515245UL) + 12345UL);
}

static boolean XcpUnlockResource(uint8 resource)
{
    uint8 cmd[6];
    uint32 seed = 0U;

    if (XcpGetSeed(resource, &seed) == FALSE) {
        return FALSE;
    }
    cmd[0] = XCP_CMD_UNLOCK;
    cmd[1] = 4U;
    WriteU32Le(&cmd[2], XcpKeyFromSeed(seed));
    XcpSendRaw(cmd, 6U);
    return XcpRespPos();
}

static void XcpBuildShortUpload(uint8 *cmd, uint32 address, uint8 count)
{
    cmd[0] = XCP_CMD_SHORT_UPLOAD;
    cmd[1] = count;
    cmd[2] = 0U;
    WriteU32Le(&cmd[3], address);
}

static void XcpBuildSetMtaStd(uint8 *cmd, uint32 address, uint8 addrExt)
{
    cmd[0] = XCP_CMD_SET_MTA;
    cmd[1] = 0U;
    cmd[2] = addrExt;
    WriteU32Le(&cmd[3], address);
}

static void XcpBuildShortDownload1(uint8 *cmd, uint32 address, uint8 data)
{
    cmd[0] = XCP_CMD_SHORT_DOWNLOAD;
    cmd[1] = 1U;
    WriteU32Le(&cmd[2], address);
    cmd[6] = data;
}

/*==============================================================================
 * XCP 会话、安全与标定读写
 *============================================================================*/
static void test_xcp_session_security_cal(void)
{
    uint8 cmd[16];
    uint8 data[8] = { 0x11U, 0x22U, 0x33U, 0x44U,
                      0x55U, 0x66U, 0x77U, 0x88U };
    uint32 seed = 0U;
    uint32 mta = 0U;
    uint8 addrExt = 0xFFU;
    uint8 state = 0xFFU;
    uint8 lock = 0U;
    Std_VersionInfoType ver;
    Xcp_StatisticsType stats;

    TEST_BEGIN("Xcp session/security/MTA/cal pages/transport CAN");
    Det_Init();
    Xcp_Init();
    g_xcpTxCount = 0U;
    g_xcpTxLen = 0U;
    g_xcpTxResult = E_OK;

    /* 未连接：CONNECT 外命令拒绝，GET_STATUS 可用。 */
    cmd[0] = XCP_CMD_GET_STATUS;
    XcpSendRaw(cmd, 1U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(0U, g_xcpTx[1]);
    TEST_ASSERT_EQ((long long)(XCP_RESOURCE_CAL_PAG |
                               XCP_RESOURCE_DAQ | XCP_RESOURCE_PGM),
                   g_xcpTx[2]);
    cmd[0] = XCP_CMD_UPLOAD;
    cmd[1] = 1U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_SEQUENCE) == TRUE);

    /* CONNECT 成功，重复连接拒绝。 */
    cmd[0] = XCP_CMD_CONNECT;
    cmd[1] = 0U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(7U, g_xcpTxLen);
    TEST_ASSERT_EQ((long long)(XCP_RESOURCE_CAL_PAG |
                               XCP_RESOURCE_DAQ | XCP_RESOURCE_PGM),
                   g_xcpTx[1]);
    TEST_ASSERT_EQ(XCP_MAX_CTO, g_xcpTx[3]);
    TEST_ASSERT_EQ(XCP_MAX_DTO, g_xcpTx[4]);
    TEST_ASSERT_EQ(XCP_PROTOCOL_VERSION, g_xcpTx[5]);
    TEST_ASSERT_EQ(XCP_TRANSPORT_VERSION, g_xcpTx[6]);
    TEST_ASSERT_EQ(E_OK, Xcp_GetSessionState(&state));
    TEST_ASSERT_EQ(XCP_SESSION_CONNECTED, state);
    cmd[0] = XCP_CMD_CONNECT;
    cmd[1] = 0U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_CMD_UNKNOWN) == TRUE);

    /* GET_ID 模式 0。 */
    cmd[0] = XCP_CMD_GET_ID;
    cmd[1] = 0U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(7U, g_xcpTxLen);
    TEST_ASSERT_EQ((long long)'S', g_xcpTx[3]);

    /* 未解锁时受保护命令被拒绝。 */
    cmd[0] = XCP_CMD_UPLOAD;
    cmd[1] = 1U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_ACCESS_LOCKED) == TRUE);

    /* 错误密钥失败，正确密钥解锁 CAL。 */
    TEST_ASSERT(XcpGetSeed(0U, &seed) == TRUE);
    cmd[0] = XCP_CMD_UNLOCK;
    cmd[1] = 4U;
    WriteU32Le(&cmd[2], (uint32)(XcpKeyFromSeed(seed) ^ 0x01UL));
    XcpSendRaw(cmd, 6U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_ACCESS_LOCKED) == TRUE);
    TEST_ASSERT(XcpUnlockResource(0U) == TRUE);
    cmd[0] = XCP_CMD_GET_STATUS;
    XcpSendRaw(cmd, 1U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(0U, (g_xcpTx[2] & XCP_RESOURCE_CAL_PAG));

    /* 标准 SET_MTA + UPLOAD/DOWNLOAD，MTA 自动后移。 */
    XcpBuildSetMtaStd(cmd, XCP_CAL_BASE_ADDRESS, 0U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    cmd[0] = XCP_CMD_DOWNLOAD;
    cmd[1] = 4U;
    memcpy(&cmd[2], data, 4U);
    XcpSendRaw(cmd, 6U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_GetMta(&mta, &addrExt));
    TEST_ASSERT_EQ(XCP_CAL_BASE_ADDRESS + 4U, mta);
    TEST_ASSERT_EQ(0U, addrExt);
    TEST_ASSERT_EQ(E_OK, Xcp_WriteCalibration(XCP_CAL_BASE_ADDRESS + 4U,
                                              &data[4], 4U));
    cmd[0] = XCP_CMD_UPLOAD;
    cmd[1] = 2U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(3U, g_xcpTxLen);
    TEST_ASSERT_EQ(0x55U, g_xcpTx[1]);
    TEST_ASSERT_EQ(0x66U, g_xcpTx[2]);

    /* 旧 6 字节 SET_MTA 兼容布局 + SHORT_UPLOAD。 */
    cmd[0] = XCP_CMD_SET_MTA;
    cmd[1] = 0U;
    WriteU32Le(&cmd[2], XCP_CAL_BASE_ADDRESS);
    XcpSendRaw(cmd, 6U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    XcpBuildShortUpload(cmd, XCP_CAL_BASE_ADDRESS, 4U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(5U, g_xcpTxLen);
    TEST_ASSERT_MEM(data, &g_xcpTx[1], 4U);

    /* SHORT_DOWNLOAD + 标定页切换隔离。 */
    XcpBuildShortDownload1(cmd, XCP_CAL_BASE_ADDRESS + 8U, 0x99U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_WriteCalibration(XCP_CAL_BASE_ADDRESS + 16U,
                                             &data[0], 1U));
    cmd[0] = XCP_CMD_SET_CAL_PAGE;
    cmd[1] = 1U;
    cmd[2] = 0U;
    WriteU32Le(&cmd[3], 0U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    XcpBuildShortUpload(cmd, XCP_CAL_BASE_ADDRESS + 16U, 1U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(0U, g_xcpTx[1]);
    cmd[0] = XCP_CMD_GET_CAL_PAGE;
    cmd[1] = 0U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(1U, g_xcpTx[2]);
    XcpBuildShortDownload1(cmd, XCP_CAL_BASE_ADDRESS + 16U, 0xB2U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    cmd[0] = XCP_CMD_SET_CAL_PAGE;
    cmd[1] = 0U;
    cmd[2] = 0U;
    WriteU32Le(&cmd[3], 0U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    XcpBuildShortUpload(cmd, XCP_CAL_BASE_ADDRESS + 16U, 1U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(0x11U, g_xcpTx[1]);
    cmd[0] = XCP_CMD_SET_CAL_PAGE;
    cmd[1] = 1U;
    cmd[2] = 0U;
    WriteU32Le(&cmd[3], 0U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    XcpBuildShortUpload(cmd, XCP_CAL_BASE_ADDRESS + 16U, 1U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(0xB2U, g_xcpTx[1]);
    TEST_ASSERT_EQ(E_OK, Xcp_GetCalibrationPage(&lock));
    TEST_ASSERT_EQ(1U, lock);
    TEST_ASSERT_EQ(E_OK, Xcp_SetCalibrationPage(0U));

    /* 地址越界拒绝（短上载/下載与 MTA 越界）。 */
    XcpBuildShortUpload(cmd, XCP_CAL_BASE_ADDRESS + 255U, 2U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_OUT_OF_RANGE) == TRUE);
    XcpBuildShortDownload1(cmd, XCP_CAL_BASE_ADDRESS + 300U, 0x55U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_OUT_OF_RANGE) == TRUE);
    XcpBuildSetMtaStd(cmd, XCP_CAL_BASE_ADDRESS + 255U, 0U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    cmd[0] = XCP_CMD_UPLOAD;
    cmd[1] = 2U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_OUT_OF_RANGE) == TRUE);

    /* 资源锁定与诊断会话互斥锁。 */
    TEST_ASSERT_EQ(E_OK, Xcp_LockResources(XCP_RESOURCE_CAL_PAG));
    cmd[0] = XCP_CMD_UPLOAD;
    cmd[1] = 1U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_ACCESS_LOCKED) == TRUE);
    TEST_ASSERT(XcpUnlockResource(0U) == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_SetDiagLock(TRUE));
    TEST_ASSERT_EQ(E_OK, Xcp_GetDiagLock(&state));
    TEST_ASSERT(state == TRUE);
    cmd[0] = XCP_CMD_UPLOAD;
    cmd[1] = 1U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_ACCESS_LOCKED) == TRUE);
    cmd[0] = XCP_CMD_GET_STATUS;
    XcpSendRaw(cmd, 1U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT((g_xcpTx[2] & XCP_RESOURCE_CAL_PAG) != 0U);
    TEST_ASSERT_EQ(E_OK, Xcp_SetDiagLock(FALSE));
    cmd[0] = XCP_CMD_UPLOAD;
    cmd[1] = 1U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespPos() == TRUE);

    /* DISCONNECT 后命令拒绝。 */
    cmd[0] = XCP_CMD_DISCONNECT;
    XcpSendRaw(cmd, 1U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_GetSessionState(&state));
    TEST_ASSERT_EQ(XCP_SESSION_DISCONNECTED, state);
    cmd[0] = XCP_CMD_UPLOAD;
    cmd[1] = 1U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_SEQUENCE) == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_GetStatistics(&stats));
    TEST_ASSERT(stats.UnlockFails >= 1U);
    TEST_ASSERT(stats.ProtectedRejects >= 3U);

    /* 公开标定 API 往返与参数检查。 */
    TEST_ASSERT_EQ(E_OK, Xcp_WriteCalibration(XCP_CAL_BASE_ADDRESS, data, 8U));
    TEST_ASSERT_EQ(E_OK, Xcp_ReadCalibration(XCP_CAL_BASE_ADDRESS,
                                            cmd, 8U));
    TEST_ASSERT_MEM(data, cmd, 8U);
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_ReadCalibration(XCP_CAL_BASE_ADDRESS,
                                                NULL_PTR, 4U));
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_WriteCalibration(XCP_CAL_BASE_ADDRESS + 250U,
                                                  data, 8U));
    TEST_ASSERT_EQ(E_OK, Xcp_SetMta(XCP_CAL_BASE_ADDRESS + 4U, 0U));
    TEST_ASSERT_EQ(E_OK, Xcp_GetMta(&mta, &addrExt));
    TEST_ASSERT_EQ(XCP_CAL_BASE_ADDRESS + 4U, mta);
    Xcp_GetVersionInfo(&ver);
    TEST_ASSERT_EQ(BSW_MODULE_ID_XCP, ver.moduleID);
    Xcp_GetVersionInfo(NULL_PTR);
    Xcp_DeInit();
}

/*==============================================================================
 * XCP DAQ 与传输层
 *============================================================================*/
static void test_xcp_daq_transport(void)
{
    uint8 cmd[16];
    uint8 var0[4] = { 0x44U, 0x33U, 0x22U, 0x11U };
    uint8 var1[4] = { 0x88U, 0x77U, 0x66U, 0x55U };
    uint8 var2[4] = { 0xEFU, 0xBEU, 0xADU, 0xDEU };
    uint8 big[20];
    uint32 i;
    uint32 ts = 0U;
    Xcp_DaqListConfigType dcfg;
    Xcp_TransportType type = XCP_TRANSPORT_CAN;
    Xcp_StatisticsType stats;

    TEST_BEGIN("Xcp DAQ periodic/event/timestamp and CAN/Eth transport");
    Det_Init();
    Xcp_Init();
    g_xcpTxCount = 0U;
    g_xcpTxLen = 0U;
    g_xcpTxResult = E_OK;
    TEST_ASSERT_EQ(E_OK, Xcp_Connect());

    TEST_ASSERT_EQ(E_OK, Xcp_WriteCalibration(XCP_CAL_BASE_ADDRESS, var0, 4U));
    TEST_ASSERT_EQ(E_OK, Xcp_WriteCalibration(XCP_CAL_BASE_ADDRESS + 4U,
                                             var1, 4U));
    TEST_ASSERT_EQ(E_OK, Xcp_WriteCalibration(XCP_CAL_BASE_ADDRESS + 12U,
                                             var2, 4U));

    /* 周期 DAQ：20ms 周期、两字节/四字节条目打包。 */
    TEST_ASSERT_EQ(E_OK, Xcp_DaqSetEntry(0U, 0U, XCP_CAL_BASE_ADDRESS, 4U,
                                         0U, 0U));
    TEST_ASSERT_EQ(E_OK, Xcp_DaqSetEntry(0U, 1U, XCP_CAL_BASE_ADDRESS + 4U,
                                         4U, 32U, 0U));
    dcfg.cycleTimeMs = 20U;
    dcfg.eventChannel = 0U;
    dcfg.prescaler = 1U;
    dcfg.priority = 1U;
    dcfg.enableTimestamp = FALSE;
    TEST_ASSERT_EQ(E_OK, Xcp_ConfigureDaqList(0U, &dcfg));
    TEST_ASSERT_EQ(E_OK, Xcp_GetDaqListConfig(0U, &dcfg));
    TEST_ASSERT_EQ(20U, dcfg.cycleTimeMs);
    TEST_ASSERT_EQ(E_OK, Xcp_StartDaq(0U));

    Xcp_DaqListConfigType badCfg = dcfg;
    badCfg.prescaler = 0U;
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_ConfigureDaqList(0U, &badCfg));
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_DaqSetEntry(0U, 0U, XCP_CAL_BASE_ADDRESS,
                                             4U, 0U, 0U));

    g_xcpTxCount = 0U;
    Xcp_MainFunction();
    TEST_ASSERT_EQ(0U, g_xcpTxCount);
    Xcp_MainFunction();
    TEST_ASSERT_EQ(1U, g_xcpTxCount);
    TEST_ASSERT_EQ(8U, g_xcpTxLen);
    TEST_ASSERT_MEM(var0, &g_xcpTx[0], 4U);
    TEST_ASSERT_MEM(var1, &g_xcpTx[4], 4U);
    TEST_ASSERT_EQ(0x11223344UL, Xcp_GetDaqSample(0U, 0U));
    TEST_ASSERT_EQ(0x55667788UL, Xcp_GetDaqSample(0U, 1U));
    Xcp_MainFunction();
    TEST_ASSERT_EQ(1U, g_xcpTxCount);
    Xcp_MainFunction();
    TEST_ASSERT_EQ(2U, g_xcpTxCount);
    TEST_ASSERT_EQ(E_OK, Xcp_StopDaq(0U));

    /* 事件触发 DAQ + 时间戳。 */
    TEST_ASSERT_EQ(E_OK, Xcp_DaqSetEntry(1U, 0U, XCP_CAL_BASE_ADDRESS + 12U,
                                         4U, 0U, 0U));
    dcfg.cycleTimeMs = 0U;
    dcfg.eventChannel = 5U;
    dcfg.prescaler = 1U;
    dcfg.priority = 2U;
    dcfg.enableTimestamp = TRUE;
    TEST_ASSERT_EQ(E_OK, Xcp_ConfigureDaqList(1U, &dcfg));
    TEST_ASSERT_EQ(E_OK, Xcp_StartDaq(1U));
    g_xcpTxCount = 0U;
    Xcp_MainFunction();
    TEST_ASSERT_EQ(0U, g_xcpTxCount);
    Xcp_Daq_TriggerEvent(5U);
    TEST_ASSERT_EQ(1U, g_xcpTxCount);
    TEST_ASSERT_EQ(8U, g_xcpTxLen);
    TEST_ASSERT_MEM(var2, &g_xcpTx[0], 4U);
    ts = ReadU32Le(&g_xcpTx[4]);
    TEST_ASSERT(ts > 0U);
    g_xcpTxCount = 0U;
    Xcp_Daq_TriggerEvent(6U);
    TEST_ASSERT_EQ(0U, g_xcpTxCount);
    TEST_ASSERT_EQ(E_OK, Xcp_StopDaq(1U));
    Xcp_Daq_TriggerEvent(5U);
    TEST_ASSERT_EQ(0U, g_xcpTxCount);
    TEST_ASSERT_EQ(E_OK, Xcp_GetStatistics(&stats));
    TEST_ASSERT(stats.DaqFrames >= 3U);
    TEST_ASSERT(stats.DaqTriggered >= 1U);

    /* DTO 偏移越界在 CAN 下拒绝，Eth 下允许更大 DTO。 */
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_DaqSetEntry(2U, 0U, XCP_CAL_BASE_ADDRESS,
                                             4U, 48U, 0U));
    TEST_ASSERT_EQ(E_OK, Xcp_SetTransport(XCP_TRANSPORT_ETH));
    TEST_ASSERT_EQ(E_OK, Xcp_GetTransport(&type));
    TEST_ASSERT_EQ(XCP_TRANSPORT_ETH, type);
    TEST_ASSERT_EQ(E_OK, Xcp_DaqSetEntry(2U, 0U, XCP_CAL_BASE_ADDRESS,
                                         4U, 48U, 0U));
    TEST_ASSERT_EQ(E_OK, Xcp_Disconnect());

    /* 以太网大帧：CONNECT 能力、20 字节 SHORT_UPLOAD 响应。 */
    cmd[0] = XCP_CMD_CONNECT;
    cmd[1] = 0U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(7U, g_xcpTxLen);
    TEST_ASSERT_EQ(255U, g_xcpTx[3]);
    TEST_ASSERT_EQ(255U, g_xcpTx[4]);
    for (i = 0U; i < 20U; ++i) {
        big[i] = (uint8)(0x80U + i);
    }
    TEST_ASSERT_EQ(E_OK, Xcp_WriteCalibration(XCP_CAL_BASE_ADDRESS + 32U,
                                             big, 20U));
    TEST_ASSERT(XcpUnlockResource(0U) == TRUE);
    XcpBuildShortUpload(cmd, XCP_CAL_BASE_ADDRESS + 32U, 20U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(21U, g_xcpTxLen);
    TEST_ASSERT_MEM(big, &g_xcpTx[1], 20U);

    /* 切回 CAN 同样命令因响应长度上限拒绝。 */
    TEST_ASSERT_EQ(E_OK, Xcp_SetTransport(XCP_TRANSPORT_CAN));
    XcpBuildShortUpload(cmd, XCP_CAL_BASE_ADDRESS + 32U, 20U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_OUT_OF_RANGE) == TRUE);

    /* CAN/Eth 发送接口长度限制与接收别名。 */
    TEST_ASSERT_EQ(E_OK, XcpCan_Send(g_xcpTx, 8U));
    TEST_ASSERT_EQ(E_NOT_OK, XcpCan_Send(g_xcpTx, 9U));
    TEST_ASSERT_EQ(E_OK, XcpEth_Send(g_xcpTx, 20U));
    TEST_ASSERT_EQ(E_NOT_OK, XcpEth_Send(g_xcpTx, 1501U));
    g_xcpTxCount = 0U;
    {
        static uint8 oversized[9];
        PduInfoType pdu;

        for (i = 0U; i < 9U; ++i) {
            oversized[i] = 0U;
        }
        oversized[0] = XCP_PID_COMMAND;
        oversized[1] = XCP_CMD_GET_STATUS;
        pdu.SduDataPtr = oversized;
        pdu.SduMetaDataPtr = NULL_PTR;
        pdu.SduLength = 9U;
        Xcp_CanRxIndication(0U, &pdu);
        TEST_ASSERT_EQ(0U, g_xcpTxCount);
        Xcp_EthRxIndication(0U, &pdu);
        TEST_ASSERT_EQ(1U, g_xcpTxCount);
        TEST_ASSERT(g_xcpTxCount >= 1U);
    }
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_ConfigureDaqList(99U, &dcfg));
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_GetDaqListConfig(0U, NULL_PTR));
    TEST_ASSERT_EQ(0UL, Xcp_GetDaqSample(99U, 0U));
    Xcp_DeInit();
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_GetTransport(&type));
}

/*==============================================================================
 * XCP PGM A/B 双区编程
 *============================================================================*/
static void test_xcp_program(void)
{
    uint8 cmd[16];
    uint8 progData[5] = { 0x10U, 0x11U, 0x12U, 0x13U, 0x14U };
    uint8 image[XCP_PROGRAM_SIZE];
    uint8 buf[8];
    uint32 crc;
    uint32 mta = 0U;
    uint8 addrExt = 0U;
    boolean programming = FALSE;
    boolean verified = FALSE;
    uint8 activeBank = 0xFFU;
    boolean valid = FALSE;
    Xcp_StatisticsType stats;

    TEST_BEGIN("Xcp PGM A/B staging/verify/commit and permission checks");
    Det_Init();
    Xcp_Init();
    g_xcpTxCount = 0U;
    g_xcpTxLen = 0U;
    TEST_ASSERT_EQ(E_OK, Xcp_Connect());

    /* 未解锁 PGM 资源时拒绝进入编程。 */
    cmd[0] = XCP_CMD_PROGRAM_START;
    cmd[1] = 0U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_ACCESS_LOCKED) == TRUE);
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_ProgramStart());

    /* 解锁 CAL/PGM 后进入编程模式，CAL 资源被互斥锁定。 */
    TEST_ASSERT(XcpUnlockResource(0U) == TRUE);
    TEST_ASSERT(XcpUnlockResource(3U) == TRUE);
    cmd[0] = XCP_CMD_PROGRAM_START;
    cmd[1] = 0U;
    XcpSendRaw(cmd, 2U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_GetProgramStatus(&programming, &verified,
                                              &activeBank));
    TEST_ASSERT(programming == TRUE);
    TEST_ASSERT_EQ(0U, activeBank);
    XcpBuildShortUpload(cmd, XCP_CAL_BASE_ADDRESS, 1U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_ACCESS_LOCKED) == TRUE);

    /* PROGRAM_CLEAR 全片擦除 + PROGRAM 写暂存区。 */
    cmd[0] = XCP_CMD_PROGRAM_CLEAR;
    cmd[1] = 0U;
    cmd[2] = 0U;
    WriteU32Le(&cmd[3], 0U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    cmd[0] = XCP_CMD_PROGRAM;
    cmd[1] = 5U;
    memcpy(&cmd[2], progData, 5U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_GetMta(&mta, &addrExt));
    TEST_ASSERT_EQ(XCP_PROGRAM_BASE_ADDRESS + 5U, mta);

    /* 有效区保持旧数据，暂存区可见新数据。 */
    for (uint32 i = 0U; i < (uint32)XCP_PROGRAM_SIZE; ++i) {
        image[i] = 0U;
    }
    memcpy(image, progData, 5U);
    TEST_ASSERT_EQ(E_OK, Xcp_ProgramRead(XCP_PROGRAM_BASE_ADDRESS, FALSE,
                                         buf, 8U));
    TEST_ASSERT_EQ(0U, buf[0]);
    TEST_ASSERT_EQ(E_OK, Xcp_ProgramRead(XCP_PROGRAM_BASE_ADDRESS, TRUE,
                                         buf, 8U));
    TEST_ASSERT_MEM(progData, buf, 5U);
    TEST_ASSERT_EQ(0U, buf[5]);

    /* CRC32 校验：错误 CRC 拒绝，正确 CRC 标记通过。 */
    crc = Crc32Calc(image, (uint32)XCP_PROGRAM_SIZE);
    cmd[0] = XCP_CMD_PROGRAM_VERIFY;
    WriteU32Le(&cmd[1], crc ^ 1UL);
    XcpSendRaw(cmd, 5U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_VERIFY) == TRUE);
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_ProgramVerify(crc ^ 1UL, &valid));
    TEST_ASSERT(valid == FALSE);
    cmd[0] = XCP_CMD_PROGRAM_VERIFY;
    WriteU32Le(&cmd[1], crc);
    XcpSendRaw(cmd, 5U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_GetProgramStatus(&programming, &verified,
                                              &activeBank));
    TEST_ASSERT(verified == TRUE);

    /* 越界编程/擦除拒绝。 */
    TEST_ASSERT_EQ(E_OK, Xcp_SetMta(XCP_PROGRAM_BASE_ADDRESS +
                                    (uint32)XCP_PROGRAM_SIZE - 2U, 0U));
    cmd[0] = XCP_CMD_PROGRAM;
    cmd[1] = 4U;
    memcpy(&cmd[2], progData, 4U);
    XcpSendRaw(cmd, 6U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_MEMORY_OVERFLOW) == TRUE);
    cmd[0] = XCP_CMD_PROGRAM_CLEAR;
    cmd[1] = 2U;
    cmd[2] = 0U;
    WriteU32Le(&cmd[3], XCP_PROGRAM_BASE_ADDRESS +
                (uint32)XCP_PROGRAM_SIZE - 1U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_OUT_OF_RANGE) == TRUE);

    /* PROGRAM_RESET 原子切换到有效区。 */
    cmd[0] = XCP_CMD_PROGRAM_RESET;
    XcpSendRaw(cmd, 1U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_GetProgramStatus(&programming, &verified,
                                              &activeBank));
    TEST_ASSERT(programming == FALSE);
    TEST_ASSERT_EQ(1U, activeBank);
    TEST_ASSERT_EQ(E_OK, Xcp_ProgramRead(XCP_PROGRAM_BASE_ADDRESS, FALSE,
                                         buf, 8U));
    TEST_ASSERT_MEM(progData, buf, 5U);
    TEST_ASSERT_EQ(0U, buf[5]);
    TEST_ASSERT_EQ(E_OK, Xcp_ProgramRead(XCP_PROGRAM_BASE_ADDRESS, TRUE,
                                         buf, 8U));
    TEST_ASSERT_EQ(0U, buf[0]);
    cmd[0] = XCP_CMD_PROGRAM;
    cmd[1] = 1U;
    cmd[2] = 0xAAU;
    XcpSendRaw(cmd, 3U);
    TEST_ASSERT(XcpRespErr(XCP_ERR_SEQUENCE) == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_GetStatistics(&stats));
    TEST_ASSERT(stats.VerifyOps >= 2U);
    TEST_ASSERT(stats.ProgramOps >= 1U);

    /* 再次编程写入另一数据并切回 bank 0。 */
    TEST_ASSERT_EQ(E_OK, Xcp_ProgramStart());
    cmd[0] = XCP_CMD_PROGRAM;
    cmd[1] = 2U;
    cmd[2] = 0xEEU;
    cmd[3] = 0xFFU;
    XcpSendRaw(cmd, 4U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_ProgramData((const uint8 *)"\x01\x02", 2U));
    /* 第二笔写入在 base+2 后，使用 bit 值不依赖字符串常量语义。 */
    cmd[0] = XCP_CMD_PROGRAM_RESET;
    XcpSendRaw(cmd, 1U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(E_OK, Xcp_GetProgramStatus(&programming, &verified,
                                              &activeBank));
    TEST_ASSERT_EQ(0U, activeBank);
    TEST_ASSERT_EQ(E_OK, Xcp_ProgramRead(XCP_PROGRAM_BASE_ADDRESS, FALSE,
                                         buf, 4U));
    TEST_ASSERT_EQ(0xEEU, buf[0]);
    TEST_ASSERT_EQ(0xFFU, buf[1]);
    TEST_ASSERT_EQ(0x01U, buf[2]);
    TEST_ASSERT_EQ(0x02U, buf[3]);

    /* 未解锁会话 API 拒绝。 */
    Xcp_DeInit();
    Xcp_Init();
    TEST_ASSERT_EQ(E_OK, Xcp_Connect());
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_ProgramStart());
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_ProgramVerify(0UL, &valid));
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_ProgramReset());
}

/*==============================================================================
 * Scm 运行监控、告警与持久化
 *============================================================================*/
static void test_scm_monitor(void)
{
    uint8 percent = 0U;
    uint8 stackPeak = 0U;
    uint8 isrStackPeak = 0U;
    uint32 taskExec = 0U;
    uint32 isrBefore = 0U;
    uint32 isrAfter = 0U;
    uint32 cycle = 0U;
    uint32 part1 = 0U;
    uint32 part2 = 0U;
    uint32 msgCount;
    uint32 metricsLen = 0U;
    uint32 offset = 0U;
    Scm_ConfigType cfg;
    Scm_StatisticsType stats;
    Scm_StatisticsType before;
    Scm_TaskStatType taskStat;
    Scm_IsrStatType isrStat;
    Scm_SchedulingStatsType sched;
    const Scm_StatisticsType *metrics;
    uint8 cmd[16];
    uint8 readBuf[4];

    TEST_BEGIN("Scm CPU/task/ISR/stack/scheduling, alerts, NvM, XCP map");
    Det_Init();
    Dlt_Init();
    Dem_Init();
    TEST_ASSERT_EQ(E_OK, Scm_FormatStorage());
    Xcp_Init();
    Scm_Init();
    TEST_ASSERT_EQ(E_OK, Scm_BindXcp());
    cfg.CpuLoadThrPermill = 600U;
    cfg.StackUsageThrPercent = 20U;
    cfg.IsrMaxTimeThrUs = 50U;
    cfg.TaskMaxTimeThrUs = 50U;
    cfg.PeriodicLogCycles = 2U;
    TEST_ASSERT_EQ(E_OK, Scm_SetConfig(&cfg));
    TEST_ASSERT_EQ(E_OK, Scm_GetConfig(&cfg));
    TEST_ASSERT_EQ(600U, cfg.CpuLoadThrPermill);
    TEST_ASSERT_EQ(E_NOT_OK, Scm_SetConfig(NULL_PTR));
    TEST_ASSERT_EQ(E_NOT_OK, Scm_SetCpuLoadThreshold(101U));

    /* 内核 tick 钩子：700‰ 过载触发日志/Dem。 */
    msgCount = Dlt_GetMessageCount();
    Scm_TotalTicksHook(1000U);
    Scm_IdleHook(300U);
    Scm_MainFunction();
    TEST_ASSERT_EQ(700U, Scm_GetCpuLoadPermill());
    TEST_ASSERT_EQ(700UL, Scm_GetCpuLoadPeakPermill());
    TEST_ASSERT_EQ(E_OK, Scm_GetCpuLoad(&percent));
    TEST_ASSERT_EQ(70U, percent);
    TEST_ASSERT_EQ(E_OK, Scm_GetStatistics(&stats));
    TEST_ASSERT_EQ(700UL, stats.CpuLoadPermill);
    TEST_ASSERT_EQ(1UL, stats.CpuOverloadFaults);
    TEST_ASSERT(stats.StackOverflowFaults >= 1U);
    TEST_ASSERT(stats.DltReports >= 1U);
    TEST_ASSERT(Dlt_GetMessageCount() > msgCount);

    /* 恢复且峰值保持。 */
    Scm_TotalTicksHook(1000U);
    Scm_IdleHook(900U);
    Scm_MainFunction();
    TEST_ASSERT_EQ(100U, Scm_GetCpuLoadPermill());
    TEST_ASSERT_EQ(700UL, Scm_GetCpuLoadPeakPermill());
    Scm_TotalTicksHook(1000U);
    Scm_IdleHook(0U);
    Scm_MainFunction();
    TEST_ASSERT_EQ(1000U, Scm_GetCpuLoadPermill());
    TEST_ASSERT_EQ(1000UL, Scm_GetCpuLoadPeakPermill());
    TEST_ASSERT_EQ(E_OK, Scm_GetStatistics(&stats));
    TEST_ASSERT_EQ(2UL, stats.CpuOverloadFaults);

    /* 任务切入/切出执行时间、阻塞时间与超限告警。 */
    msgCount = Dlt_GetMessageCount();
    Scm_TaskSwitchInHook(1U);
    TEST_ASSERT_EQ(E_OK, Scm_GetTaskStatistics(1U, &taskStat));
    TEST_ASSERT_EQ(1UL, taskStat.ActivateCnt);
    TEST_ASSERT(taskStat.InExecution == TRUE);
    Scm_TaskSwitchOutHook(1U);
    TEST_ASSERT_EQ(E_OK, Scm_GetTaskStatistics(1U, &taskStat));
    TEST_ASSERT(taskStat.MaxExecTimeUs >= 100U);
    TEST_ASSERT(taskStat.InExecution == FALSE);
    taskExec = Scm_GetTaskMaxExecTime(1U);
    TEST_ASSERT_EQ(taskStat.MaxExecTimeUs, taskExec);
    TEST_ASSERT_EQ(E_OK, Scm_GetStatistics(&stats));
    TEST_ASSERT(stats.TaskOvertimeFaults >= 1U);
    TEST_ASSERT(stats.TaskMaxExecTimeUs[1] == taskExec);
    TEST_ASSERT(Dlt_GetMessageCount() > msgCount);
    Scm_TaskBlockedHook(1U, 250U);
    TEST_ASSERT_EQ(E_OK, Scm_GetTaskStatistics(1U, &taskStat));
    TEST_ASSERT_EQ(250UL, taskStat.BlockedTimeUs);
    TEST_ASSERT_EQ(E_OK, Scm_GetStatistics(&stats));
    TEST_ASSERT_EQ(250UL, stats.TaskBlockedTimeUs[1]);

    /* ISR 进入/退出、执行时间与嵌套深度。 */
    TEST_ASSERT_EQ(E_OK, Scm_GetIsrCount(2U, &isrBefore));
    Scm_IsrEnterHook(2U);
    Scm_IsrEnterHook(3U);
    Scm_IsrExitHook(3U);
    Scm_IsrExitHook(2U);
    TEST_ASSERT_EQ(E_OK, Scm_GetIsrCount(2U, &isrAfter));
    TEST_ASSERT_EQ(isrBefore + 1U, isrAfter);
    TEST_ASSERT_EQ(E_OK, Scm_GetIsrStatistics(3U, &isrStat));
    TEST_ASSERT(isrStat.TriggerCount >= 1U);
    TEST_ASSERT(isrStat.MaxExecTimeUs >= 100U);
    TEST_ASSERT_EQ(E_OK, Scm_GetStatistics(&stats));
    TEST_ASSERT_EQ(2U, stats.IsrMaxNestingDepth);
    TEST_ASSERT(stats.IsrMaxNestingDepth >= 2U);
    TEST_ASSERT(stats.IsrMaxTimeUs >= 100U);
    TEST_ASSERT(stats.IsrOvertimeFaults >= 1U);
    TEST_ASSERT(Scm_GetIsrMaxTimeUs() >= 100U);

    /* 栈峰值百分比。 */
    stackPeak = Scm_GetStackPeakPercent(7U);
    isrStackPeak = Scm_GetIsrStackPeakPercent();
    TEST_ASSERT_EQ(56U, stackPeak);
    TEST_ASSERT_EQ(25U, isrStackPeak);
    TEST_ASSERT_EQ(0U, Scm_GetStackPeakPercent(99U));

    /* 调度与实时性统计扩展。 */
    for (cycle = 0U; cycle < 6U; ++cycle) {
        Scm_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, Scm_GetSchedulingStats(&part1, &part2));
    TEST_ASSERT(part1 > 0U);
    TEST_ASSERT(part2 <= 4U);
    TEST_ASSERT_EQ(E_OK, Scm_GetSchedulingStatsEx(&sched));
    TEST_ASSERT(sched.ContextSwitches == part1);
    TEST_ASSERT(sched.ReadyQueueMax == part2);
    TEST_ASSERT_EQ(E_OK, Scm_GetStatistics(&stats));
    TEST_ASSERT(sched.Preemptions == stats.Preemptions);
    TEST_ASSERT(sched.PriorityInversions == stats.PriorityInversions);
    TEST_ASSERT(sched.MaxScheduleLatencyUs == stats.MaxScheduleLatencyUs);
    TEST_ASSERT(Scm_GetPerfSample(0U, &part1) == E_OK);

    /* 持久化：峰值、任务执行时间与故障计数掉电恢复。 */
    TEST_ASSERT_EQ(E_OK, Scm_GetStatistics(&before));
    TEST_ASSERT_EQ(E_OK, Scm_FlushPersistence());
    Scm_Init();
    TEST_ASSERT_EQ(before.CpuLoadPeakPermill, Scm_GetCpuLoadPeakPermill());
    TEST_ASSERT_EQ(before.TaskMaxExecTimeUs[1], Scm_GetTaskMaxExecTime(1U));
    TEST_ASSERT_EQ(before.TaskStackPeakPercent[7],
                   Scm_GetStackPeakPercent(7U));
    TEST_ASSERT_EQ(before.IsrStackPeakPercent, Scm_GetIsrStackPeakPercent());
    TEST_ASSERT_EQ(E_OK, Scm_GetStatistics(&stats));
    TEST_ASSERT_EQ(before.CpuOverloadFaults, stats.CpuOverloadFaults);
    TEST_ASSERT_EQ(before.StackOverflowFaults, stats.StackOverflowFaults);
    TEST_ASSERT_EQ(before.TaskOvertimeFaults, stats.TaskOvertimeFaults);
    TEST_ASSERT_EQ(before.IsrOvertimeFaults, stats.IsrOvertimeFaults);
    TEST_ASSERT_EQ(before.IsrMaxTimeUs, stats.IsrMaxTimeUs);

    /* 格式化 NV 后恢复默认空统计。 */
    TEST_ASSERT_EQ(E_OK, Scm_FormatStorage());
    Scm_Init();
    TEST_ASSERT_EQ(0UL, Scm_GetCpuLoadPeakPermill());
    TEST_ASSERT_EQ(0UL, Scm_GetTaskMaxExecTime(1U));

    /* XCP 只读指标区读取与写保护。 */
    Xcp_Init();
    TEST_ASSERT_EQ(E_OK, Scm_BindXcp());
    Scm_TotalTicksHook(1000U);
    Scm_IdleHook(700U);
    Scm_MainFunction();
    metrics = Scm_GetXcpMetrics(&metricsLen);
    TEST_ASSERT(metrics != NULL_PTR);
    TEST_ASSERT_EQ((uint32)sizeof(Scm_StatisticsType), metricsLen);
    offset = (uint32)((const uint8 *)&metrics->CpuLoadPeakPermill -
                      (const uint8 *)metrics);
    TEST_ASSERT_EQ(300UL, metrics->CpuLoadPeakPermill);
    TEST_ASSERT_EQ(E_OK, Xcp_MemoryRead(SCM_XCP_BASE_ADDRESS + offset, 0U,
                                        readBuf, 4U));
    TEST_ASSERT_EQ(300UL, ReadU32Le(readBuf));
    TEST_ASSERT_EQ(E_NOT_OK, Xcp_MemoryWrite(SCM_XCP_BASE_ADDRESS + offset,
                                             0U, readBuf, 4U));

    TEST_ASSERT_EQ(E_OK, Xcp_SetTransport(XCP_TRANSPORT_CAN));
    TEST_ASSERT_EQ(E_OK, Xcp_Connect());
    TEST_ASSERT(XcpUnlockResource(0U) == TRUE);
    XcpBuildShortUpload(cmd, SCM_XCP_BASE_ADDRESS + offset, 4U);
    XcpSendRaw(cmd, 7U);
    TEST_ASSERT(XcpRespPos() == TRUE);
    TEST_ASSERT_EQ(5U, g_xcpTxLen);
    TEST_ASSERT_EQ(300UL, ReadU32Le(&g_xcpTx[1]));
    {
        uint8 data = 0x55U;

        XcpBuildShortDownload1(cmd, SCM_XCP_BASE_ADDRESS + offset, data);
        XcpSendRaw(cmd, 7U);
        TEST_ASSERT(XcpRespErr(XCP_ERR_WRITE_PROTECTED) == TRUE);
    }
    Xcp_DeInit();
    Scm_DeInit();
    TEST_ASSERT_EQ(E_OK, Scm_FormatStorage());
}

/**
 * @brief  标定与监控栈主机测试入口。
 */
void run_cal_stack_tests(void)
{
    test_xcp_session_security_cal();
    test_xcp_daq_transport();
    test_xcp_program();
    test_scm_monitor();
}
