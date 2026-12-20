/**
 * @file    crypto_selftest.c
 * @brief   SmartCarOs 密码栈主机自检（Crypto/KeyM/CryIf/Csm/Fvm/SecOC/IdsM/E2E）。
 *
 * 本文件是独立可执行的自检程序（不参与 CMake 的 test_*.c 收集），
 * 通过 tests/host/crypto_selftest_stubs.c 提供 Det/NvM/PduR/Com 桩。
 *
 * 构建与运行（Linux/WSL，仓库根目录）：
 * @code
 *   gcc -std=c99 -Wall -Wextra \
 *       -I BSW/Common/api -I LIB/MemMap -I BSW/com/PduR/api \
 *       -I BSW/diag/Dem/api -I BSW/diag/Dlt/api -I BSW/diag/FiM/api \
 *       -I BSW/crypto/Crypto/api -I BSW/crypto/KeyM/api \
 *       -I BSW/crypto/CryIf/api -I BSW/crypto/Csm/api \
 *       -I BSW/crypto/Fvm/api -I BSW/crypto/SecOC/api \
 *       -I BSW/crypto/IdsM/api -I BSW/crypto/E2E/api \
 *       -I tests/host \
 *       tests/host/crypto_selftest.c tests/host/crypto_selftest_stubs.c \
 *       BSW/crypto/Crypto/src/Crypto.c BSW/crypto/KeyM/src/KeyM.c \
 *       BSW/crypto/CryIf/src/CryIf.c BSW/crypto/Csm/src/Csm.c \
 *       BSW/crypto/Fvm/src/Fvm.c BSW/crypto/SecOC/src/SecOC.c \
 *       BSW/crypto/IdsM/src/IdsM.c BSW/crypto/E2E/src/E2E.c \
 *       -o /tmp/crypto_selftest && /tmp/crypto_selftest
 * @endcode
 */

#include <stdio.h>
#include <string.h>

#include "Crypto.h"
#include "KeyM.h"
#include "CryIf.h"
#include "Csm.h"
#include "Fvm.h"
#include "IdsM.h"
#include "SecOC.h"
#include "E2E.h"

#include "crypto_selftest_stubs.h"

static int g_failures;
static uint32 g_alarmCount;

#define CHECK(cond)                                                        \
    do {                                                                   \
        if (!(cond)) {                                                     \
            printf("  FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);        \
            ++g_failures;                                                  \
        }                                                                  \
    } while (0)

/* NIST AES-128 测试密钥，也是 Crypto 的内建默认密钥。 */
static const uint8 s_key[16] = {
    0x2BU, 0x7EU, 0x15U, 0x16U, 0x28U, 0xAEU, 0xD2U, 0xA6U,
    0xABU, 0xF7U, 0x15U, 0x88U, 0x09U, 0xCFU, 0x4FU, 0x3CU
};

static const uint8 s_msg16[16] = {
    0x6BU, 0xC1U, 0xBEU, 0xE2U, 0x2EU, 0x40U, 0x9FU, 0x96U,
    0xE9U, 0x3DU, 0x7EU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2AU
};

static const uint8 s_msg40[40] = {
    0x6BU, 0xC1U, 0xBEU, 0xE2U, 0x2EU, 0x40U, 0x9FU, 0x96U,
    0xE9U, 0x3DU, 0x7EU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2AU,
    0xAEU, 0x2DU, 0x8AU, 0x57U, 0x1EU, 0x03U, 0xACU, 0x9CU,
    0x9EU, 0xB7U, 0x6FU, 0xACU, 0x45U, 0xAFU, 0x8EU, 0x51U,
    0x30U, 0xC8U, 0x1CU, 0x46U, 0xA3U, 0x5CU, 0xE4U, 0x11U
};

static const uint8 s_msg64[64] = {
    0x6BU, 0xC1U, 0xBEU, 0xE2U, 0x2EU, 0x40U, 0x9FU, 0x96U,
    0xE9U, 0x3DU, 0x7EU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2AU,
    0xAEU, 0x2DU, 0x8AU, 0x57U, 0x1EU, 0x03U, 0xACU, 0x9CU,
    0x9EU, 0xB7U, 0x6FU, 0xACU, 0x45U, 0xAFU, 0x8EU, 0x51U,
    0x30U, 0xC8U, 0x1CU, 0x46U, 0xA3U, 0x5CU, 0xE4U, 0x11U,
    0xE5U, 0xFBU, 0xC1U, 0x19U, 0x1AU, 0x0AU, 0x52U, 0xEFU,
    0xF6U, 0x9FU, 0x24U, 0x45U, 0xDFU, 0x4FU, 0x9BU, 0x17U,
    0xADU, 0x2BU, 0x41U, 0x7BU, 0xE6U, 0x6CU, 0x37U, 0x10U
};

/* RFC 4493 期望值。 */
static const uint8 s_macEmpty[16] = {
    0xBBU, 0x1DU, 0x69U, 0x29U, 0xE9U, 0x59U, 0x37U, 0x28U,
    0x7FU, 0xA3U, 0x7DU, 0x12U, 0x9BU, 0x75U, 0x67U, 0x46U
};
static const uint8 s_mac16[16] = {
    0x07U, 0x0AU, 0x16U, 0xB4U, 0x6BU, 0x4DU, 0x41U, 0x44U,
    0xF7U, 0x9BU, 0xDDU, 0x9DU, 0xD0U, 0x4AU, 0x28U, 0x7CU
};
static const uint8 s_mac40[16] = {
    0xDFU, 0xA6U, 0x67U, 0x47U, 0xDEU, 0x9AU, 0xE6U, 0x30U,
    0x30U, 0xCAU, 0x32U, 0x61U, 0x14U, 0x97U, 0xC8U, 0x27U
};
static const uint8 s_mac64[16] = {
    0x51U, 0xF0U, 0xBEU, 0xBFU, 0x7EU, 0x3BU, 0x9DU, 0x92U,
    0xFCU, 0x49U, 0x74U, 0x17U, 0x79U, 0x36U, 0x3CU, 0xFEU
};

static const uint8 s_shaAbc[32] = {
    0xBAU, 0x78U, 0x16U, 0xBFU, 0x8FU, 0x01U, 0xCFU, 0xEAU,
    0x41U, 0x41U, 0x40U, 0xDEU, 0x5DU, 0xAEU, 0x22U, 0x23U,
    0xB0U, 0x03U, 0x61U, 0xA3U, 0x96U, 0x17U, 0x7AU, 0x9CU,
    0xB4U, 0x10U, 0xFFU, 0x61U, 0xF2U, 0x00U, 0x15U, 0xADU
};

static const uint8 s_shaEmpty[32] = {
    0xE3U, 0xB0U, 0xC4U, 0x42U, 0x98U, 0xFCU, 0x1CU, 0x14U,
    0x9AU, 0xFBU, 0xF4U, 0xC8U, 0x99U, 0x6FU, 0xB9U, 0x24U,
    0x27U, 0xAEU, 0x41U, 0xE4U, 0x64U, 0x9BU, 0x93U, 0x4CU,
    0xA4U, 0x95U, 0x99U, 0x1BU, 0x78U, 0x52U, 0xB8U, 0x55U
};

/* 56 字节消息（NIST CAVP），覆盖"填充占满整块"的边界路径。 */
static const char s_shaMsg56[] =
    "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";

static const uint8 s_sha56[32] = {
    0x24U, 0x8DU, 0x6AU, 0x61U, 0xD2U, 0x06U, 0x38U, 0xB8U,
    0xE5U, 0xC0U, 0x26U, 0x93U, 0x0CU, 0x3EU, 0x60U, 0x39U,
    0xA3U, 0x3CU, 0xE4U, 0x59U, 0x64U, 0xFFU, 0x21U, 0x67U,
    0xF6U, 0xECU, 0xEDU, 0xD4U, 0x19U, 0xDBU, 0x06U, 0xC1U
};

/*==============================================================================
 * 弱符号覆盖：记录严重事件告警次数
 *============================================================================*/
void IdsM_Hal_Alarm(uint16 eventId)
{
    (void)eventId;
    ++g_alarmCount;
}

/*==============================================================================
 * Crypto / KeyM
 *============================================================================*/
static void Test_Crypto(void)
{
    uint8 mac[16];
    uint8 digest[32];
    uint8 cipher[64];
    uint8 plain[64];
    uint32 length;
    Std_VersionInfoType version;

    KeyM_Init();
    CHECK(KeyM_SetKey(1U, s_key, 16U) == E_OK);
    Crypto_Init();

    length = 16U;
    CHECK(Crypto_MacGenerate(1U, NULL_PTR, 0U, mac, &length) == E_OK);
    CHECK(length == 16U);
    CHECK(memcmp(mac, s_macEmpty, 16U) == 0);

    length = 16U;
    CHECK(Crypto_MacGenerate(1U, s_msg16, 16U, mac, &length) == E_OK);
    CHECK(memcmp(mac, s_mac16, 16U) == 0);

    length = 16U;
    CHECK(Crypto_MacGenerate(1U, s_msg40, 40U, mac, &length) == E_OK);
    CHECK(memcmp(mac, s_mac40, 16U) == 0);

    length = 16U;
    CHECK(Crypto_MacGenerate(1U, s_msg64, 64U, mac, &length) == E_OK);
    CHECK(memcmp(mac, s_mac64, 16U) == 0);

    length = 16U;
    CHECK(Crypto_MacGenerate(1U, s_msg16, 16U, mac, &length) == E_OK);
    CHECK(Crypto_MacVerify(1U, s_msg16, 16U, mac, 4U) == E_OK);
    CHECK(Crypto_MacVerify(1U, s_msg16, 16U, mac, 16U) == E_OK);
    mac[7] = (uint8)(mac[7] ^ 0x5AU);
    CHECK(Crypto_MacVerify(1U, s_msg16, 16U, mac, 16U) == E_NOT_OK);

    length = 32U;
    CHECK(Crypto_Hash((const uint8 *)"abc", 3U, digest, &length) == E_OK);
    CHECK(length == 32U);
    CHECK(memcmp(digest, s_shaAbc, 32U) == 0);

    length = 32U;
    CHECK(Crypto_Hash(NULL_PTR, 0U, digest, &length) == E_OK);
    CHECK(memcmp(digest, s_shaEmpty, 32U) == 0);

    length = 32U;
    CHECK(Crypto_Hash((const uint8 *)s_shaMsg56, 56U, digest, &length) == E_OK);
    CHECK(memcmp(digest, s_sha56, 32U) == 0);

    CHECK(Crypto_Encrypt(1U, s_msg64, 64U, cipher) == E_OK);
    CHECK(memcmp(cipher, s_msg64, 64U) != 0);
    CHECK(Crypto_Decrypt(1U, cipher, 64U, plain) == E_OK);
    CHECK(memcmp(plain, s_msg64, 64U) == 0);

    CHECK(Crypto_MacGenerate(1U, s_msg16, 16U, mac, NULL_PTR) == E_NOT_OK);
    CHECK(Crypto_Encrypt(1U, NULL_PTR, 16U, cipher) == E_NOT_OK);

    Crypto_GetVersionInfo(&version);
    CHECK(version.vendorID == SMARTCAROS_VENDOR_ID);
    CHECK(version.moduleID == BSW_MODULE_ID_CRYPTO);
    CHECK(version.sw_major_version == SMARTCAROS_SW_MAJOR_VERSION);
}

static void Test_KeyM(void)
{
    uint8 key[16];
    uint32 length;
    uint8 status = 0xFFU;

    KeyM_Init();

    length = 16U;
    CHECK(KeyM_GetKey(1U, key, &length) == E_NOT_OK);
    CHECK(KeyM_GetKeyStatus(1U, &status) == E_OK);
    CHECK(status == KEYM_STATUS_INVALID);

    CHECK(KeyM_SetKey(1U, s_key, 16U) == E_OK);
    length = 16U;
    CHECK(KeyM_GetKey(1U, key, &length) == E_OK);
    CHECK(length == 16U);
    CHECK(memcmp(key, s_key, 16U) == 0);
    CHECK(KeyM_GetKeyStatus(1U, &status) == E_OK);
    CHECK(status == KEYM_STATUS_VALID);

    CHECK(KeyM_SetKey(1U, s_key, 15U) == E_NOT_OK);
    CHECK(KeyM_SetKey(99U, s_key, 16U) == E_NOT_OK);
    CHECK(KeyM_SetKey(1U, NULL_PTR, 16U) == E_NOT_OK);

    CHECK(KeyM_UpdateKey(1U) == E_OK);
    CHECK(KeyM_UpdateKey(2U) == E_NOT_OK);
    CHECK(KeyM_GetKeyStatus(2U, &status) == E_OK);
    CHECK(status == KEYM_STATUS_INVALID);
}

/*==============================================================================
 * CryIf / Csm
 *============================================================================*/
static void Test_CryIfCsm(void)
{
    uint8 mac[16];
    uint8 digest[32];
    uint8 cipher[8];
    uint8 plain[8];
    uint32 length;
    uint32 i;

    Crypto_Init();
    CryIf_Init();
    Csm_Init();

    length = 16U;
    CHECK(Csm_MacGenerate(0U, 1U, s_msg16, 16U, mac, &length) == E_OK);
    CHECK(length == 16U);
    CHECK(memcmp(mac, s_mac16, 16U) == 0);
    CHECK(Csm_GetJobStatus(0U) == CSM_JOB_OK);

    length = 32U;
    CHECK(Csm_Hash(8U, 1U, (const uint8 *)"abc", 3U, digest, &length) == E_OK);
    CHECK(memcmp(digest, s_shaAbc, 32U) == 0);
    CHECK(Csm_GetJobStatus(8U) == CSM_JOB_OK);

    for (i = 0U; i < 8U; ++i) {
        plain[i] = (uint8)(0x10U + i);
    }
    CHECK(Csm_Encrypt(4U, 1U, plain, 8U, cipher) == E_OK);
    CHECK(Csm_Decrypt(4U, 1U, cipher, 8U, digest) == E_OK);
    CHECK(memcmp(digest, plain, 8U) == 0);

    /* 作业 4 配置为对称加解密，不应接受 MAC 请求。 */
    length = 16U;
    CHECK(Csm_MacGenerate(4U, 1U, s_msg16, 16U, mac, &length) == E_NOT_OK);
    CHECK(Csm_MacGenerate(99U, 1U, s_msg16, 16U, mac, &length) == E_NOT_OK);
    CHECK(Csm_GetJobStatus(99U) == CSM_JOB_IDLE);

    length = 16U;
    CHECK(CryIf_MacGenerate(2U, CRYIF_KEY_FROM_JOB, s_msg16, 16U, mac,
                            &length) == E_OK);
    CHECK(memcmp(mac, s_mac16, 16U) == 0);
    CHECK(CryIf_GetJobStatus(2U) == CRYIF_JOB_OK);

    Csm_MainFunction();
    CHECK(Csm_GetJobStatus(0U) == CSM_JOB_OK);
}

/*==============================================================================
 * Fvm
 *============================================================================*/
static void Test_Fvm(void)
{
    Fvm_CheckResultType result = FVM_CHECK_DISABLED;
    uint32 value = 0xFFFFFFFFUL;
    uint32 i;

    HostStubs_ResetNvm();
    Fvm_Init();
    Fvm_MainFunction();

    CHECK(Fvm_GetFreshnessValue(0U, &value) == E_OK);
    CHECK(value == 0U);
    CHECK(Fvm_SyncFreshnessValue(0U) == E_OK);
    CHECK(Fvm_SyncFreshnessValue(0U) == E_OK);
    CHECK(Fvm_SyncFreshnessValue(0U) == E_OK);
    CHECK(Fvm_GetFreshnessValue(0U, &value) == E_OK);
    CHECK(value == 3U);
    CHECK(Fvm_GetFreshnessCounter(0U, &value) == E_OK);
    CHECK(value == 3U);

    /* 首帧建立基线，随后按 32 位窗口判定。 */
    CHECK(Fvm_CheckFreshnessValue(1U, 100U, &result) == E_OK);
    CHECK(result == FVM_CHECK_FRESH);
    CHECK(Fvm_CheckFreshnessValue(1U, 100U, &result) == E_NOT_OK);
    CHECK(result == FVM_CHECK_REPEATED);
    CHECK(Fvm_CheckFreshnessValue(1U, 60U, &result) == E_NOT_OK);
    CHECK(result == FVM_CHECK_TOO_OLD);
    CHECK(Fvm_CheckFreshnessValue(1U, 99U, &result) == E_OK);
    CHECK(result == FVM_CHECK_FRESH);
    CHECK(Fvm_CheckFreshnessValue(1U, 99U, &result) == E_NOT_OK);
    CHECK(result == FVM_CHECK_REPEATED);
    CHECK(Fvm_CheckFreshnessValue(99U, 1U, &result) == E_NOT_OK);

    CHECK(Fvm_SetFreshnessValue(2U, 50U) == E_OK);
    CHECK(Fvm_GetFreshnessCounter(2U, &value) == E_OK);
    CHECK(value == 50U);

    /* 周期持久化：100 次主函数后提交全局基准（当前最大计数器 50）。 */
    for (i = 0U; i < 100U; ++i) {
        Fvm_MainFunction();
    }
    CHECK(g_nvmWriteCount > 0U);

    Fvm_Init();
    Fvm_MainFunction();
    CHECK(Fvm_GetFreshnessCounter(0U, &value) == E_OK);
    CHECK(value == 50U);
    CHECK(Fvm_GetFreshnessCounter(2U, &value) == E_OK);
    CHECK(value == 50U);

    /* 恢复后基线已建立：恢复值本身必须被拒绝。 */
    CHECK(Fvm_CheckFreshnessValue(0U, 50U, &result) == E_NOT_OK);
    CHECK(result == FVM_CHECK_REPEATED);

    Fvm_GetVersionInfo(NULL_PTR);
}

/*==============================================================================
 * IdsM
 *============================================================================*/
static void Test_IdsM(void)
{
    uint16 count = 0U;
    uint16 eventId = 0U;
    uint8 severity = 0xFFU;
    uint32 timestamp = 0U;
    uint32 i;

    IdsM_Init();

    CHECK(IdsM_ReportEvent(0x0100U, IDSM_SEVERITY_INFO) == E_OK);
    CHECK(IdsM_ReportEvent(0x0101U, IDSM_SEVERITY_MAJOR) == E_OK);
    CHECK(IdsM_ReportEvent(0x0102U, IDSM_SEVERITY_CRITICAL) == E_OK);
    CHECK(g_alarmCount == 1U);
    CHECK(IdsM_ReportEvent(0x0103U, 9U) == E_NOT_OK);

    CHECK(IdsM_GetEventCount(&count) == E_OK);
    CHECK(count == 3U);
    CHECK(IdsM_GetEvent(0U, &eventId, &severity, &timestamp) == E_OK);
    CHECK(eventId == 0x0100U);
    CHECK(severity == IDSM_SEVERITY_INFO);
    CHECK(IdsM_GetEvent(2U, &eventId, &severity, &timestamp) == E_OK);
    CHECK(eventId == 0x0102U);
    CHECK(severity == IDSM_SEVERITY_CRITICAL);
    CHECK(IdsM_GetEvent(3U, &eventId, &severity, &timestamp) == E_NOT_OK);

    IdsM_MainFunction();
    IdsM_MainFunction();
    CHECK(IdsM_GetEvent(0U, &eventId, &severity, &timestamp) == E_OK);
    CHECK(timestamp == 0U);

    /* 环形缓冲溢出：仅保留最近 32 条。 */
    for (i = 0U; i < 40U; ++i) {
        CHECK(IdsM_ReportEvent((uint16)(0x0200U + i), IDSM_SEVERITY_WARNING)
              == E_OK);
    }
    CHECK(IdsM_GetEventCount(&count) == E_OK);
    CHECK(count == 32U);
    CHECK(IdsM_GetEvent(0U, &eventId, &severity, &timestamp) == E_OK);
    CHECK(eventId == 0x0208U);
    CHECK(IdsM_GetEvent(31U, &eventId, &severity, &timestamp) == E_OK);
    CHECK(eventId == (uint16)(0x0200U + 0x27U));

    CHECK(IdsM_GetEventCount(NULL_PTR) == E_NOT_OK);
    {
        Std_VersionInfoType version;

        IdsM_GetVersionInfo(&version);
        CHECK(version.moduleID == BSW_MODULE_ID_IDSM);
    }
}

/*==============================================================================
 * E2E
 *============================================================================*/
static void Test_E2E(void)
{
    uint8 frame[8];
    uint8 txCounter = 0U;
    uint8 rxCounter = 0U;
    uint8 status = 0xFFU;
    uint32 i;

    E2E_Init();

    for (i = 0U; i < 8U; ++i) {
        frame[i] = (uint8)(0xA0U + i);
    }

    /* Profile 01：Data ID 0x0001，计数器写入 byte0 低 4 位。 */
    CHECK(E2E_Protect(E2E_PROFILE_01, frame, 8U, &txCounter) == E_OK);
    CHECK(txCounter == 1U);
    CHECK(frame[0] == 0x00U);
    CHECK(frame[1] == 0x01U);

    CHECK(E2E_Check(E2E_PROFILE_01, frame, 8U, &rxCounter, &status) == E_OK);
    CHECK(status == E2E_STATUS_OK);
    CHECK(rxCounter == 1U);

    CHECK(E2E_Check(E2E_PROFILE_01, frame, 8U, &rxCounter, &status) == E_OK);
    CHECK(status == E2E_STATUS_REPEATED);

    /* 计数器跳变。 */
    txCounter = 5U;
    CHECK(E2E_Protect(E2E_PROFILE_01, frame, 8U, &txCounter) == E_OK);
    CHECK(frame[0] == 0x05U);
    rxCounter = 1U;
    CHECK(E2E_Check(E2E_PROFILE_01, frame, 8U, &rxCounter, &status) == E_OK);
    CHECK(status == E2E_STATUS_WRONGSEQUENCE);
    CHECK(rxCounter == 6U);

    /* CRC 错误。 */
    frame[4] = (uint8)(frame[4] ^ 0x01U);
    CHECK(E2E_Check(E2E_PROFILE_01, frame, 8U, &rxCounter, &status) == E_NOT_OK);
    CHECK(status == E2E_STATUS_ERROR);

    /* Profile 02：CRC-16 占 byte2..3。 */
    for (i = 0U; i < 8U; ++i) {
        frame[i] = (uint8)(0x50U + i);
    }
    txCounter = 0U;
    rxCounter = 0U;
    CHECK(E2E_Protect(E2E_PROFILE_02, frame, 8U, &txCounter) == E_OK);
    CHECK(frame[0] == 0x00U);
    CHECK(frame[1] == 0x02U);
    CHECK(E2E_Check(E2E_PROFILE_02, frame, 8U, &rxCounter, &status) == E_OK);
    CHECK(status == E2E_STATUS_OK);

    CHECK(E2E_Check(E2E_PROFILE_02, frame, 8U, &rxCounter, &status) == E_OK);
    CHECK(status == E2E_STATUS_REPEATED);

    frame[3] = (uint8)(frame[3] ^ 0x80U);
    CHECK(E2E_Check(E2E_PROFILE_02, frame, 8U, &rxCounter, &status)
          == E_NOT_OK);
    CHECK(status == E2E_STATUS_ERROR);

    CHECK(E2E_Protect(9U, frame, 8U, &txCounter) == E_NOT_OK);
    CHECK(E2E_Protect(E2E_PROFILE_01, frame, 2U, &txCounter) == E_NOT_OK);
    CHECK(E2E_Protect(E2E_PROFILE_02, frame, 3U, &txCounter) == E_NOT_OK);
}

/*==============================================================================
 * SecOC 端到端（PduR 回环）
 *============================================================================*/
static void Test_SecOC(void)
{
    PduInfoType txInfo;
    PduInfoType badInfo;
    uint8 payload[8];
    uint8 tampered[64];
    uint32 i;

    HostStubs_ResetNvm();
    KeyM_Init();
    CHECK(KeyM_SetKey(1U, s_key, 16U) == E_OK);
    Crypto_Init();
    CryIf_Init();
    Csm_Init();
    Fvm_Init();
    IdsM_Init();
    SecOC_Init();

    for (i = 0U; i < 8U; ++i) {
        payload[i] = (uint8)(0x11U + i);
    }
    txInfo.SduDataPtr = payload;
    txInfo.SduMetaDataPtr = NULL_PTR;
    txInfo.SduLength = 8U;

    CHECK(SecOC_Transmit(0U, &txInfo) == E_OK);
    CHECK(g_pduRTxCount == 1U);
    CHECK(g_lastSecOCLength == 16U);
    CHECK(g_comRxCount == 1U);
    CHECK(g_comRxLength == 8U);
    CHECK(memcmp(g_comRxData, payload, 8U) == 0);
    CHECK(SecOC_VerifyStatus(0U) == E_OK);

    /* 第二帧：新鲜度递增，仍应通过。 */
    CHECK(SecOC_Transmit(0U, &txInfo) == E_OK);
    CHECK(g_comRxCount == 2U);
    CHECK(memcmp(g_comRxData, payload, 8U) == 0);

    /* 重放上一帧：拒绝且不上送 Com。 */
    {
        PduInfoType replayInfo;

        replayInfo.SduDataPtr = g_lastSecOCFrame;
        replayInfo.SduMetaDataPtr = NULL_PTR;
        replayInfo.SduLength = g_lastSecOCLength;
        SecOC_RxIndication(0U, &replayInfo);
    }
    CHECK(SecOC_GetReplayCount() == 1U);
    CHECK(g_comRxCount == 2U);

    /* 篡改载荷：MAC 校验失败。 */
    (void)memcpy(tampered, g_lastSecOCFrame, g_lastSecOCLength);
    tampered[0] = (uint8)(tampered[0] ^ 0xFFU);
    {
        PduInfoType tamperInfo;

        tamperInfo.SduDataPtr = tampered;
        tamperInfo.SduMetaDataPtr = NULL_PTR;
        tamperInfo.SduLength = g_lastSecOCLength;
        SecOC_RxIndication(0U, &tamperInfo);
    }
    CHECK(SecOC_GetAuthFailureCount() == 1U);
    CHECK(g_comRxCount == 2U);
    CHECK(SecOC_VerifyStatus(0U) == E_NOT_OK);

    /* 参数检查。 */
    badInfo.SduDataPtr = payload;
    badInfo.SduMetaDataPtr = NULL_PTR;
    badInfo.SduLength = 0U;
    CHECK(SecOC_Transmit(0U, &badInfo) == E_NOT_OK);
    CHECK(SecOC_Transmit(0U, NULL_PTR) == E_NOT_OK);
    CHECK(SecOC_Transmit(99U, &txInfo) == E_NOT_OK);

    /* 短帧应被拒绝。 */
    badInfo.SduLength = 4U;
    SecOC_RxIndication(0U, &badInfo);

    /* 校验结果老化。 */
    CHECK(SecOC_Transmit(0U, &txInfo) == E_OK);
    CHECK(SecOC_VerifyStatus(0U) == E_OK);
    for (i = 0U; i < 6U; ++i) {
        SecOC_MainFunction();
    }
    CHECK(SecOC_VerifyStatus(0U) == E_NOT_OK);

    SecOC_DeInit();
    CHECK(SecOC_Transmit(0U, &txInfo) == E_NOT_OK);
    SecOC_Init();
}

/*==============================================================================
 * main
 *============================================================================*/
int main(void)
{
    printf("SmartCarOs crypto stack host test\n");
    printf("=================================\n");

    printf("[Crypto/KeyM]\n");
    Test_Crypto();
    Test_KeyM();

    printf("[CryIf/Csm]\n");
    Test_CryIfCsm();

    printf("[Fvm]\n");
    Test_Fvm();

    printf("[IdsM]\n");
    Test_IdsM();

    printf("[E2E]\n");
    Test_E2E();

    printf("[SecOC]\n");
    Test_SecOC();

    printf("=================================\n");
    if (g_failures == 0) {
        printf("ALL TESTS PASSED\n");
        return 0;
    }
    printf("%d CHECK(S) FAILED\n", g_failures);
    return 1;
}
