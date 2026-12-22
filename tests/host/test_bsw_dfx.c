/**
 * @file    test_bsw_dfx.c
 * @brief   BSW integration tests for OS extensions and DFX output channels.
 */

#include <string.h>

#include "test_framework.h"
#include "Scm.h"
#include "Dlt.h"
#include "Dem.h"
#include "Xcp.h"
#include "Det.h"

static void test_scm_dfx_bsw_integration(void)
{
    Scm_DfxStatusType status;
    uint32_t msg_before;
    uint32_t len = 0U;
    const Scm_DfxStatusType *metrics;
    uint8_t data[8] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U };
    uint8_t read_buf[4];
    uint8_t dem_status = 0U;
    uint32_t offset;

    TEST_BEGIN("Scm BSW integration: DLT/Dem/XCP/NvM DFX channels");
    Det_Init();
    Dlt_Init();
    Dem_Init();
    Xcp_Init();
    TEST_ASSERT_EQ(E_OK, Scm_FormatStorage());
    Scm_Init();
    TEST_ASSERT_EQ(E_OK, Scm_BindXcp());
    TEST_ASSERT_EQ(E_OK, Scm_BindDfxXcp());

    msg_before = Dlt_GetMessageCount();
    TEST_ASSERT_EQ(E_OK, Scm_ReportProtectionError(16U, 0x1234U));
    TEST_ASSERT_EQ(E_OK, Scm_ReportProtectionError(16U, 0x1234U));
    TEST_ASSERT_EQ(E_OK, Scm_ReportProtectionError(16U, 0x1234U));
    TEST_ASSERT_EQ(E_OK, Scm_ReportDfxEvent(SCM_EVENT_DFX_SNAPSHOT, 0x55U));
    TEST_ASSERT(Dlt_GetMessageCount() > msg_before);

    TEST_ASSERT_EQ(E_OK, Scm_GetDfxStatus(&status));
    TEST_ASSERT(status.ProtectionErrorCount >= 3U);
    TEST_ASSERT(status.DfxEventCount >= 1U);
    TEST_ASSERT_EQ(16U, status.LastErrorCode);
    TEST_ASSERT_EQ(0x1234U, status.LastErrorParam);

    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(SCM_DEM_EVENT_PROTECTION,
                                            &dem_status));
    TEST_ASSERT((dem_status & DEM_STATUS_TEST_FAILED) != 0U);

    TEST_ASSERT_EQ(E_OK, Scm_StoreDfxSnapshot(data, (uint16)sizeof(data),
                                              0xAABBCCDDU));
    TEST_ASSERT_EQ(E_OK, Scm_GetDfxStatus(&status));
    TEST_ASSERT_EQ(0xAABBCCDDU, status.LastSnapshotChecksum);
    TEST_ASSERT_EQ((uint32)sizeof(data), status.LastSnapshotLength);
    TEST_ASSERT_EQ(E_OK, Scm_BindDfxXcp());

    metrics = Scm_GetDfxXcpMetrics(&len);
    TEST_ASSERT(metrics != NULL_PTR);
    TEST_ASSERT_EQ((uint32)sizeof(Scm_DfxStatusType), len);
    offset = (uint32)((const uint8 *)&metrics->LastErrorCode -
                      (const uint8 *)metrics);
    TEST_ASSERT_EQ(E_OK, Xcp_MemoryRead(SCM_DFX_XCP_BASE_ADDRESS + offset,
                                        0U, read_buf, 4U));
    TEST_ASSERT_EQ(16U, read_buf[0]);
    TEST_ASSERT_EQ(0U, read_buf[1]);

    TEST_ASSERT_EQ(E_OK, Scm_FlushPersistence());
    Scm_Init();
    TEST_ASSERT_EQ(E_OK, Scm_GetDfxStatus(&status));
    TEST_ASSERT_EQ(0xAABBCCDDU, status.LastSnapshotChecksum);
    TEST_ASSERT(status.ProtectionErrorCount >= 3U);

    TEST_ASSERT_EQ(E_OK, Scm_FormatStorage());
    Scm_Init();
    TEST_ASSERT_EQ(E_OK, Scm_GetDfxStatus(&status));
    TEST_ASSERT_EQ(0U, status.ProtectionErrorCount);
}

void run_bsw_dfx_tests(void)
{
    test_scm_dfx_bsw_integration();
}
