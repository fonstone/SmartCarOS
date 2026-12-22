/**
 * @file    test_bsw_services.c
 * @brief   K1-K4 BSW service-layer completion tests.
 */

#include <string.h>

#include "test_framework.h"
#include "EcuM.h"
#include "BswM.h"
#include "StbM.h"
#include "Tm.h"
#include "IoHwAb.h"
#include "WdgM.h"
#include "Det.h"
#include "Dfs.h"
#include "Bsw_Common.h"
#include "Dio.h"
#include "Gpt.h"
#include "ComM.h"
#include "Dcm.h"
#include "Dlt.h"

static uint32 Test_TmCallbackCount;
static uint32 Test_TmCallbackId;

static boolean Test_Cond[4];
static uint32 Test_ActionCalls[4];

static boolean Test_RuleCond0(void) { return Test_Cond[0]; }
static boolean Test_RuleCond1(void) { return Test_Cond[1]; }
static boolean Test_RuleCond2(void) { return Test_Cond[2]; }
static boolean Test_RuleCond3(void) { return Test_Cond[3]; }
static void Test_RuleAction0(void) { ++Test_ActionCalls[0]; }
static void Test_RuleAction1(void) { ++Test_ActionCalls[1]; }
static void Test_RuleAction2(void) { ++Test_ActionCalls[2]; }
static void Test_RuleAction3(void) { ++Test_ActionCalls[3]; }

/* Custom rule table used via BswM_SetRuleTable for deterministic tests. */
static const BswM_RuleType Test_BswM_Rules[4] = {
    { Test_RuleCond1, Test_RuleAction1, 0U, TRUE, BSWM_MODE_SHUTDOWN, NULL, FALSE },
    { Test_RuleCond0, Test_RuleAction0, 1U, TRUE, BSWM_MODE_RUN, NULL, FALSE },
    { Test_RuleCond2, Test_RuleAction2, 2U, FALSE, BSWM_MODE_COM_FULL, NULL, FALSE },
    { Test_RuleCond3, Test_RuleAction3, 3U, TRUE, BSWM_MODE_COM_NO, NULL, FALSE }
};

static void Test_TmCallback(void)
{
    ++Test_TmCallbackCount;
    ++Test_TmCallbackId;
}

static uint32 Test_DetCbCount;
static uint16 Test_DetCbModule;
static uint8 Test_DetCbApi;
static uint8 Test_DetCbError;

static void Test_DetCallback(uint16 ModuleId, uint8 InstanceId,
                             uint8 ApiId, uint8 ErrorId)
{
    (void)InstanceId;
    ++Test_DetCbCount;
    Test_DetCbModule = ModuleId;
    Test_DetCbApi = ApiId;
    Test_DetCbError = ErrorId;
}

static void test_ecum_service_flow(void)
{
    EcuM_StateType state;
    EcuM_WakeupSourceType wake;

    TEST_BEGIN("K1 EcuM: 8-state flow, wakeup, sleep and shutdown");

    Det_Init();
    EcuM_Init_PreOS();
    TEST_ASSERT_EQ(ECUM_STATE_PRE_OS, EcuM_GetState());
    TEST_ASSERT(EcuM_IsInitialized() == TRUE);
    EcuM_StartOS();
    TEST_ASSERT_EQ(ECUM_STATE_START_OS, EcuM_GetState());
    EcuM_Init_PostOS();
    TEST_ASSERT_EQ(ECUM_STATE_RUN, EcuM_GetState());

    TEST_ASSERT_EQ(E_OK, EcuM_RequestRUN(0U));
    TEST_ASSERT_EQ(E_OK, EcuM_ReleaseRUN(0U));
    TEST_ASSERT_EQ(E_OK, EcuM_RequestRUN());
    TEST_ASSERT_EQ(E_OK, EcuM_ReleaseRUN());

    EcuM_SetWakeupSource(ECUM_WAKEUP_CAN);
    wake = EcuM_GetWakeupSource();
    TEST_ASSERT((wake & ECUM_WAKEUP_CAN) != 0U);
    TEST_ASSERT_EQ(E_OK, EcuM_SelectWakeupSource(ECUM_WAKEUP_RTC));
    TEST_ASSERT(EcuM_IsWakeupSourceValid(ECUM_WAKEUP_RTC) == TRUE);
    TEST_ASSERT_EQ(E_NOT_OK, EcuM_CheckWakeup(ECUM_WAKEUP_PIN));

    EcuM_GoSleep();
    TEST_ASSERT_EQ(ECUM_STATE_SLEEP, EcuM_GetState());
    EcuM_Wakeup(ECUM_WAKEUP_PIN);
    state = EcuM_GetState();
    TEST_ASSERT_EQ(ECUM_STATE_RUN, state);
    wake = EcuM_GetWakeupSource();
    TEST_ASSERT((wake & ECUM_WAKEUP_PIN) != 0U);

    TEST_ASSERT_EQ(E_OK, EcuM_SelectShutdownTarget(
                              ECUM_SHUTDOWN_TARGET_SLEEP, 0U));
    TEST_ASSERT_EQ(E_OK, EcuM_GoDown(0U));
    TEST_ASSERT_EQ(ECUM_STATE_SLEEP, EcuM_GetState());
    TEST_ASSERT_EQ(E_OK, EcuM_SelectShutdownTarget(
                              ECUM_SHUTDOWN_TARGET_OFF, 0U));
    EcuM_Shutdown();
    TEST_ASSERT_EQ(ECUM_STATE_OFF, EcuM_GetState());
}

static void test_bswm_rule_engine(void)
{
    uint32 i;
    uint8 mode;
    BswM_ModeType current;
    ComM_ModeType comMode = COMM_NO_COMMUNICATION;

    TEST_BEGIN("K2 BswM: priority, edge runOnce and multi-requester modes");

    EcuM_Init();
    BswM_Init();
    TEST_ASSERT_EQ(E_OK, BswM_SetRuleTable(Test_BswM_Rules, 4U));
    for (i = 0U; i < 4U; ++i) {
        Test_Cond[i] = FALSE;
        Test_ActionCalls[i] = 0U;
    }

    Test_Cond[0] = TRUE;
    Test_Cond[1] = TRUE;
    BswM_MainFunction();
    TEST_ASSERT_EQ(0U, Test_ActionCalls[0]);
    TEST_ASSERT_EQ(1U, Test_ActionCalls[1]);
    current = BswM_GetCurrentMode();
    TEST_ASSERT_EQ(BSWM_MODE_SHUTDOWN, current);
    BswM_MainFunction();
    TEST_ASSERT_EQ(1U, Test_ActionCalls[1]);

    Test_Cond[1] = FALSE;
    BswM_MainFunction();
    TEST_ASSERT_EQ(1U, Test_ActionCalls[0]);
    current = BswM_GetCurrentMode();
    TEST_ASSERT_EQ(BSWM_MODE_RUN, current);
    BswM_MainFunction();
    TEST_ASSERT_EQ(1U, Test_ActionCalls[0]);

    Test_Cond[0] = FALSE;
    Test_Cond[2] = TRUE;
    BswM_MainFunction();
    BswM_MainFunction();
    TEST_ASSERT_EQ(2U, Test_ActionCalls[2]);
    current = BswM_GetCurrentMode();
    TEST_ASSERT_EQ(BSWM_MODE_COM_FULL, current);

    Test_Cond[2] = FALSE;
    Test_Cond[3] = TRUE;
    BswM_MainFunction();
    BswM_MainFunction();
    TEST_ASSERT_EQ(1U, Test_ActionCalls[3]);

    TEST_ASSERT_EQ(E_OK, BswM_RequestModeByRequester(0U, BSWM_MODE_RUN));
    TEST_ASSERT_EQ(E_OK, BswM_RequestModeByRequester(1U, BSWM_MODE_RUN));
    TEST_ASSERT((BswM_GetModeRequests() & (1UL << BSWM_MODE_RUN)) != 0U);
    TEST_ASSERT_EQ(E_OK, BswM_ReleaseMode(0U, BSWM_MODE_RUN));
    TEST_ASSERT((BswM_GetModeRequests() & (1UL << BSWM_MODE_RUN)) != 0U);
    TEST_ASSERT_EQ(E_OK, BswM_ReleaseMode(1U, BSWM_MODE_RUN));
    TEST_ASSERT((BswM_GetModeRequests() & (1UL << BSWM_MODE_RUN)) == 0U);

    TEST_ASSERT_EQ(E_OK, BswM_RequestMode(BSWM_MODE_COM_FULL, TRUE));
    TEST_ASSERT((BswM_GetModeRequests() &
                 (1UL << BSWM_MODE_COM_FULL)) != 0U);
    TEST_ASSERT_EQ(E_OK, BswM_RequestMode(BSWM_MODE_COM_FULL, FALSE));
    TEST_ASSERT((BswM_GetModeRequests() &
                 (1UL << BSWM_MODE_COM_FULL)) == 0U);
    TEST_ASSERT_EQ(E_NOT_OK, BswM_RequestMode(99U, TRUE));

    ComM_Init();
    BswM_Action_ComFull();
    (void)ComM_GetRequestedMode(0U, &comMode);
    TEST_ASSERT_EQ(COMM_FULL_COMMUNICATION, comMode);
    (void)mode;
}

static void test_stbm_service(void)
{
    StbM_TimeType time;
    StbM_TimeType setTime;
    StbM_TimeStampType offset;
    StbM_TimeBaseStateType state;

    TEST_BEGIN("K3 StbM: time-base states, sync, offset and timeout");

    StbM_Init();
    state = StbM_GetTimeBaseState(0U);
    TEST_ASSERT_EQ(STBM_TIMEBASE_UNSYNCHRONIZED, state);
    TEST_ASSERT_EQ(E_OK, StbM_GetTime(0U, &time));
    TEST_ASSERT_EQ(0U, time.seconds);
    TEST_ASSERT_EQ(0U, time.nanoseconds);
    TEST_ASSERT_EQ(STBM_TIME_LOCAL, time.status);

    StbM_MainFunction();
    TEST_ASSERT_EQ(E_OK, StbM_GetTime(0U, &time));
    TEST_ASSERT(time.nanoseconds >= 1000000UL);

    setTime.seconds = 100U;
    setTime.nanoseconds = 0U;
    setTime.status = STBM_STATUS_OK;
    TEST_ASSERT_EQ(E_OK, StbM_SetGlobalTime(0U, &setTime));
    state = StbM_GetTimeBaseState(0U);
    TEST_ASSERT_EQ(STBM_TIMEBASE_SYNCHRONIZED, state);
    TEST_ASSERT_EQ(E_OK, StbM_GetTime(0U, &time));
    TEST_ASSERT_EQ(100U, time.seconds);
    TEST_ASSERT((time.status & STBM_TIME_SYNCED) != 0U);

    offset.seconds = 1U;
    offset.nanoseconds = 0U;
    TEST_ASSERT_EQ(E_OK, StbM_SetOffset(0U, &offset));
    StbM_MainFunction();
    TEST_ASSERT_EQ(E_OK, StbM_GetTime(0U, &time));
    TEST_ASSERT_EQ(101U, time.seconds);
    StbM_MainFunction();
    TEST_ASSERT_EQ(E_OK, StbM_GetTime(0U, &time));
    TEST_ASSERT_EQ(101U, time.seconds);

    for (uint32 i = 0U; i < 105U; ++i) {
        StbM_MainFunction();
    }
    state = StbM_GetTimeBaseState(0U);
    TEST_ASSERT_EQ(STBM_TIMEBASE_UNSYNCHRONIZED, state);
    TEST_ASSERT_EQ(E_OK, StbM_GetTime(0U, &time));
    TEST_ASSERT((time.status & STBM_STATUS_TIMEOUT) != 0U);
    TEST_ASSERT_EQ(E_NOT_OK, StbM_GetTime(99U, &time));
}

static void test_tm_service(void)
{
    TEST_BEGIN("K3 Tm: predefined timers, expiry, stop and callback");

    Gpt_Init();
    Tm_Init();
    Test_TmCallbackCount = 0U;
    Test_TmCallbackId = 0U;

    TEST_ASSERT_EQ(E_NOT_OK, Tm_Start(99U, 10U));
    TEST_ASSERT_EQ(E_NOT_OK, Tm_Start(TM_TIMER_1MS, 70000000UL));
    TEST_ASSERT_EQ(E_OK, Tm_SetCallback(TM_TIMER_1MS, Test_TmCallback));
    TEST_ASSERT_EQ(E_NOT_OK, Tm_SetCallback(99U, Test_TmCallback));

    TEST_ASSERT_EQ(E_OK, Tm_Start(TM_TIMER_1MS, 30U));
    TEST_ASSERT(Tm_IsExpired(TM_TIMER_1MS) == FALSE);
    Tm_MainFunction();
    Tm_MainFunction();
    TEST_ASSERT(Tm_IsExpired(TM_TIMER_1MS) == FALSE);
    Tm_MainFunction();
    TEST_ASSERT(Tm_IsExpired(TM_TIMER_1MS) == TRUE);
    TEST_ASSERT_EQ(1U, Test_TmCallbackCount);
    TEST_ASSERT_EQ(1U, Test_TmCallbackId);
    Tm_MainFunction();
    TEST_ASSERT_EQ(1U, Test_TmCallbackCount);

    Tm_Stop(TM_TIMER_1MS);
    TEST_ASSERT(Tm_IsExpired(TM_TIMER_1MS) == FALSE);
    TEST_ASSERT(Tm_IsExpired(99U) == FALSE);
}

static void test_iohwab_service(void)
{
    boolean value = FALSE;
    uint16 analog = 0U;

    TEST_BEGIN("K3 IoHwAb: direction, inversion, read/write/toggle");

    Dio_Init();
    IoHwAb_Init();
    TEST_ASSERT_EQ(E_OK, IoHwAb_DigitalRead(0U, &value));
    TEST_ASSERT(value == FALSE);
    TEST_ASSERT_EQ(E_OK, IoHwAb_DigitalRead(1U, &value));
    TEST_ASSERT(value == TRUE);
    TEST_ASSERT_EQ(E_NOT_OK, IoHwAb_DigitalRead(2U, &value));
    TEST_ASSERT_EQ(E_NOT_OK, IoHwAb_DigitalRead(99U, &value));
    TEST_ASSERT_EQ(E_NOT_OK, IoHwAb_DigitalRead(0U, NULL_PTR));

    TEST_ASSERT_EQ(E_OK, IoHwAb_DigitalWrite(2U, TRUE));
    TEST_ASSERT_EQ(DIO_LEVEL_HIGH, Dio_ReadChannel(0U));
    TEST_ASSERT_EQ(E_OK, IoHwAb_DigitalToggle(2U));
    TEST_ASSERT_EQ(DIO_LEVEL_LOW, Dio_ReadChannel(0U));
    TEST_ASSERT_EQ(E_OK, IoHwAb_DigitalWrite(3U, FALSE));
    TEST_ASSERT_EQ(DIO_LEVEL_HIGH, Dio_ReadChannel(1U));
    TEST_ASSERT_EQ(E_OK, IoHwAb_DigitalWrite(3U, TRUE));
    TEST_ASSERT_EQ(DIO_LEVEL_LOW, Dio_ReadChannel(1U));
    TEST_ASSERT_EQ(E_NOT_OK, IoHwAb_DigitalWrite(0U, TRUE));
    TEST_ASSERT_EQ(E_NOT_OK, IoHwAb_DigitalToggle(99U));
    TEST_ASSERT_EQ(E_OK, IoHwAb_ReadAnalog(4U, &analog));
}

static void test_wdgm_service(void)
{
    WdgM_LocalStatusType status = WDGM_LOCAL_STATUS_OK;
    uint32 i;

    TEST_BEGIN("K4 WdgM: Alive/Deadline/Logical supervision and fault action");

    WdgM_Init();
    for (i = 0U; i < 9U; ++i) {
        WdgM_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, WdgM_GetLocalStatus(0U, &status));
    TEST_ASSERT_EQ(WDGM_LOCAL_STATUS_OK, status);
    WdgM_MainFunction();
    TEST_ASSERT_EQ(E_OK, WdgM_GetLocalStatus(0U, &status));
    TEST_ASSERT_EQ(WDGM_LOCAL_STATUS_EXPIRED, status);
    WdgM_Alive(0U);
    TEST_ASSERT_EQ(E_OK, WdgM_GetLocalStatus(0U, &status));
    TEST_ASSERT_EQ(WDGM_LOCAL_STATUS_OK, status);

    WdgM_StartDeadline(1U);
    for (i = 0U; i < 6U; ++i) {
        WdgM_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, WdgM_GetLocalStatus(1U, &status));
    TEST_ASSERT_EQ(WDGM_LOCAL_STATUS_EXPIRED, status);
    WdgM_CheckpointReached(1U, 2U);
    TEST_ASSERT_EQ(E_OK, WdgM_GetLocalStatus(1U, &status));
    TEST_ASSERT_EQ(WDGM_LOCAL_STATUS_OK, status);

    WdgM_StartDeadline(1U);
    WdgM_StopDeadline(1U);
    WdgM_LogicalCheck(2U, FALSE);
    TEST_ASSERT_EQ(E_OK, WdgM_GetLocalStatus(2U, &status));
    TEST_ASSERT_EQ(WDGM_LOCAL_STATUS_EXPIRED, status);
    WdgM_LogicalCheck(2U, TRUE);
    TEST_ASSERT_EQ(E_OK, WdgM_GetLocalStatus(2U, &status));
    TEST_ASSERT_EQ(WDGM_LOCAL_STATUS_OK, status);
    TEST_ASSERT_EQ(E_OK, WdgM_CheckpointReached(0U, 1U));
    TEST_ASSERT_EQ(E_NOT_OK, WdgM_CheckpointReached(0U, 0U));
}

static void test_common_utils(void)
{
    uint32 value = 0U;
    uint8 data[4] = { 0x12U, 0x34U, 0x56U, 0x78U };

    TEST_BEGIN("K4 Common: bit ops, CRC, endian, align, clamp, interpolate");

    SET_BIT(value, 3U);
    TEST_ASSERT_EQ(0x08U, value);
    TEST_ASSERT(GET_BIT(value, 3U) == TRUE);
    CLR_BIT(value, 3U);
    TEST_ASSERT_EQ(0U, value);
    TEST_ASSERT_EQ(0x0FU, BIT_MASK(4U));

    TEST_ASSERT_EQ(0x3412U, Bsw_Swap16(0x1234U));
    TEST_ASSERT_EQ(0x78563412UL, Bsw_Swap32(0x12345678UL));
    TEST_ASSERT_EQ(0x1234U, Bsw_ReadBe16(data));
    TEST_ASSERT_EQ(0x12345678UL, Bsw_ReadBe32(data));
    TEST_ASSERT_EQ(0x3412U, Bsw_ReadLe16(data));
    TEST_ASSERT_EQ(0x78563412UL, Bsw_ReadLe32(data));

    TEST_ASSERT_EQ(0x29B1U, Bsw_Crc16((const uint8 *)"123456789", 9U));
    TEST_ASSERT_EQ(0xCBF43926UL, Bsw_Crc32((const uint8 *)"123456789", 9U));
    TEST_ASSERT_EQ(0xDFU, Bsw_Crc8((const uint8 *)"123456789", 9U));

    TEST_ASSERT_EQ(16U, Bsw_AlignUp(13U, 8U));
    TEST_ASSERT_EQ(16U, Bsw_AlignUp(16U, 8U));
    TEST_ASSERT_EQ(10U, Bsw_ClampU32(20U, 0U, 10U));
    TEST_ASSERT_EQ(5U, Bsw_ClampU32(5U, 0U, 10U));
    TEST_ASSERT_EQ(50U, Bsw_LinearInterpolate(5U, 0U, 0U, 10U, 100U));
    TEST_ASSERT_EQ(0U, Bsw_LinearInterpolate(5U, 1U, 0U, 1U, 100U));
    TEST_ASSERT_EQ(90U, Bsw_FirstOrderFilter(100U, 50U, 80U));
}

static void test_dfs_service(void)
{
    uint16 handle = 0U;
    uint16 readLen = 0U;
    uint16 fileLen = 0U;
    uint8 writeData[4] = { 1U, 2U, 3U, 4U };
    uint8 readData[8];
    uint8 count = 0U;
    Dfs_FileInfoType info;
    Dfs_FileInfoType list[4];

    TEST_BEGIN("K4 Dfs: file create/open/read/write/seek/permission/list");

    Dfs_Init();
    Dfs_Format();
    TEST_ASSERT_EQ(E_OK, Dfs_CreateFile("cal.dat",
                                        DFS_PERM_READ | DFS_PERM_WRITE));
    TEST_ASSERT_EQ(E_NOT_OK, Dfs_CreateFile("cal.dat", DFS_PERM_READ));

    TEST_ASSERT_EQ(E_OK, Dfs_OpenFile("cal.dat", DFS_OPEN_WRITE, &handle));
    TEST_ASSERT_EQ(E_OK, Dfs_WriteFile(handle, writeData, 4U));
    TEST_ASSERT_EQ(E_OK, Dfs_CloseFile(handle));
    TEST_ASSERT_EQ(E_OK, Dfs_GetFileSize("cal.dat", &fileLen));
    TEST_ASSERT_EQ(4U, fileLen);

    TEST_ASSERT_EQ(E_OK, Dfs_OpenFile("cal.dat", DFS_OPEN_READ, &handle));
    (void)memset(readData, 0, sizeof(readData));
    TEST_ASSERT_EQ(E_OK, Dfs_ReadFile(handle, readData, 8U, &readLen));
    TEST_ASSERT_EQ(4U, readLen);
    TEST_ASSERT_MEM(writeData, readData, 4U);
    TEST_ASSERT_EQ(E_OK, Dfs_RewindFile(handle));
    TEST_ASSERT_EQ(E_OK, Dfs_CloseFile(handle));

    TEST_ASSERT_EQ(E_OK, Dfs_GetFileInfo("cal.dat", &info));
    TEST_ASSERT_EQ(4U, info.Size);
    TEST_ASSERT_EQ(0U, strcmp(info.Name, "cal.dat"));
    TEST_ASSERT_EQ(E_OK, Dfs_ListFiles(list, 4U, &count));
    TEST_ASSERT_EQ(1U, count);
    TEST_ASSERT_EQ(0U, strcmp(list[0].Name, "cal.dat"));

    TEST_ASSERT_EQ(E_OK, Dfs_SetFilePermissions("cal.dat", DFS_PERM_READ));
    TEST_ASSERT_EQ(E_NOT_OK, Dfs_OpenFile("cal.dat", DFS_OPEN_WRITE, &handle));
    TEST_ASSERT_EQ(E_OK, Dfs_OpenFile("cal.dat", DFS_OPEN_READ, &handle));
    TEST_ASSERT_EQ(E_OK, Dfs_CloseFile(handle));
    TEST_ASSERT_EQ(E_OK, Dfs_DeleteFile("cal.dat"));
    TEST_ASSERT_EQ(E_NOT_OK, Dfs_OpenFile("cal.dat", DFS_OPEN_READ, &handle));
    TEST_ASSERT_EQ(E_NOT_OK, Dfs_GetFileSize("missing", &fileLen));
}

static void test_det_service(void)
{
    Det_ErrorEntryType entry;
    uint32 msgBefore;

    TEST_BEGIN("K4 Det: per-module count, callback and DLT output");

    Det_Init();
    Det_Start();
    Det_Clear();
    Dlt_Init();
    Test_DetCbCount = 0U;
    Test_DetCbModule = 0U;
    Test_DetCbApi = 0U;
    Test_DetCbError = 0U;
    msgBefore = Dlt_GetMessageCount();

    Det_RegisterCallback(Test_DetCallback);
    TEST_ASSERT_EQ(E_OK, Det_ReportError(BSW_MODULE_ID_COM, 1U, 2U, 3U));
    TEST_ASSERT_EQ(E_OK, Det_ReportError(BSW_MODULE_ID_COM, 1U, 2U, 3U));
    TEST_ASSERT_EQ(E_OK, Det_ReportError(BSW_MODULE_ID_CAN, 0U, 1U, 1U));
    TEST_ASSERT_EQ(3U, Det_GetErrorCount());
    TEST_ASSERT_EQ(2U, Det_GetErrorCount(BSW_MODULE_ID_COM));
    TEST_ASSERT_EQ(1U, Det_GetErrorCount(BSW_MODULE_ID_CAN));
    TEST_ASSERT_EQ(0U, Det_GetErrorCount(BSW_MODULE_ID_ETH));
    TEST_ASSERT_EQ(3U, Test_DetCbCount);
    TEST_ASSERT_EQ(BSW_MODULE_ID_CAN, Test_DetCbModule);
    TEST_ASSERT_EQ(1U, Test_DetCbApi);
    TEST_ASSERT_EQ(1U, Test_DetCbError);
    TEST_ASSERT(Det_GetLastError(&entry) == TRUE);
    TEST_ASSERT_EQ(BSW_MODULE_ID_CAN, entry.ModuleId);
    TEST_ASSERT(Dlt_GetMessageCount() > msgBefore);
    TEST_ASSERT_EQ(E_NOT_OK, Det_ReportError(0U, 0U, 0U, 0U));
    Det_SetCallback(NULL_PTR);
}

void run_bsw_services_tests(void)
{
    test_ecum_service_flow();
    test_bswm_rule_engine();
    test_stbm_service();
    test_tm_service();
    test_iohwab_service();
    test_wdgm_service();
    test_common_utils();
    test_dfs_service();
    test_det_service();
}
