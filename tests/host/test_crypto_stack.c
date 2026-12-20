/**
 * @file    test_crypto_stack.c
 * @brief   安全与加密栈主机测试：Crypto/KeyM/CryIf/Csm/Fvm/SecOC/IdsM/E2E。
 */

#include <string.h>

#include "test_framework.h"

#include "Crypto.h"
#include "KeyM.h"
#include "CryIf.h"
#include "Csm.h"
#include "Fvm.h"
#include "SecOC.h"
#include "IdsM.h"
#include "E2E.h"
#include "Det.h"
#include "Dem.h"
#include "Dlt.h"
#include "FiM.h"
#include "PduR.h"
#include "Com.h"
#include "Can.h"
#include "CanIf.h"
#include "NvM.h"
#include "MemIf.h"
#include "Fee.h"
#include "Ea.h"
#include "Fls.h"
#include "Eep.h"

/* NIST AES-128 测试密钥。 */
static const uint8 s_key[16] = {
    0x2BU, 0x7EU, 0x15U, 0x16U, 0x28U, 0xAEU, 0xD2U, 0xA6U,
    0xABU, 0xF7U, 0x15U, 0x88U, 0x09U, 0xCFU, 0x4FU, 0x3CU
};

static const uint8 s_msg16[16] = {
    0x6BU, 0xC1U, 0xBEU, 0xE2U, 0x2EU, 0x40U, 0x9FU, 0x96U,
    0xE9U, 0x3DU, 0x7EU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2AU
};

/* RFC 4493 CMAC(key, msg16)。 */
static const uint8 s_mac16[16] = {
    0x07U, 0x0AU, 0x16U, 0xB4U, 0x6BU, 0x4DU, 0x41U, 0x44U,
    0xF7U, 0x9BU, 0xDDU, 0x9DU, 0xD0U, 0x4AU, 0x28U, 0x7CU
};

/* FIPS-197 AES-128 ECB 向量。 */
static const uint8 s_aesPlain[16] = {
    0x32U, 0x43U, 0xF6U, 0xA8U, 0x88U, 0x5AU, 0x30U, 0x8DU,
    0x31U, 0x31U, 0x98U, 0xA2U, 0xE0U, 0x37U, 0x07U, 0x34U
};
static const uint8 s_aesCipher[16] = {
    0x39U, 0x25U, 0x84U, 0x1DU, 0x02U, 0xDCU, 0x09U, 0xFBU,
    0xDCU, 0x11U, 0x85U, 0x97U, 0x19U, 0x6AU, 0x0BU, 0x32U
};

/* NIST SP 800-38A AES-128 CBC 向量（首块）。 */
static const uint8 s_cbcPlain[16] = {
    0x6BU, 0xC1U, 0xBEU, 0xE2U, 0x2EU, 0x40U, 0x9FU, 0x96U,
    0xE9U, 0x3DU, 0x7EU, 0x11U, 0x73U, 0x93U, 0x17U, 0x2AU
};
static const uint8 s_cbcIv[16] = {
    0x00U, 0x01U, 0x02U, 0x03U, 0x04U, 0x05U, 0x06U, 0x07U,
    0x08U, 0x09U, 0x0AU, 0x0BU, 0x0CU, 0x0DU, 0x0EU, 0x0FU
};
static const uint8 s_cbcCipher[16] = {
    0x76U, 0x49U, 0xABU, 0xACU, 0x81U, 0x19U, 0xB2U, 0x46U,
    0xCEU, 0xE9U, 0x8EU, 0x9BU, 0x12U, 0xE9U, 0x19U, 0x7DU
};

/* HMAC-SHA256(key=s_key, "Hi There")。 */
static const uint8 s_hmac[32] = {
    0x8FU, 0x77U, 0x35U, 0x4DU, 0xC7U, 0x03U, 0x0FU, 0x55U,
    0x61U, 0xF9U, 0x39U, 0x68U, 0xD0U, 0x55U, 0x66U, 0xD3U,
    0xA3U, 0x8BU, 0x21U, 0x37U, 0xACU, 0x49U, 0xAFU, 0xBCU,
    0x1FU, 0x3DU, 0xE1U, 0x4FU, 0xF1U, 0x04U, 0x14U, 0x16U
};

/* SHA-256("abc")。 */
static const uint8 s_shaAbc[32] = {
    0xBAU, 0x78U, 0x16U, 0xBFU, 0x8FU, 0x01U, 0xCFU, 0xEAU,
    0x41U, 0x41U, 0x40U, 0xDEU, 0x5DU, 0xAEU, 0x22U, 0x23U,
    0xB0U, 0x03U, 0x61U, 0xA3U, 0x96U, 0x17U, 0x7AU, 0x9CU,
    0xB4U, 0x10U, 0xFFU, 0x61U, 0xF2U, 0x00U, 0x15U, 0xADU
};

/*==============================================================================
 * 弱钩子覆盖计数
 *============================================================================*/
static uint32 g_fvmOverflowCalls;
static uint32 g_idsmAlarmCalls;

void Fvm_Hal_TriggerKeyUpdate(uint32 fvmId)
{
    (void)fvmId;
    ++g_fvmOverflowCalls;
}

void IdsM_Hal_Alarm(uint16 eventId)
{
    (void)eventId;
    ++g_idsmAlarmCalls;
}

/*==============================================================================
 * 多驱动路由测试桩
 *============================================================================*/
static uint32 g_mockMacCalls;

static Std_ReturnType MockMacGenerate(uint32 keySlot, uint8 algId,
                                      const uint8 *pData, uint32 Len,
                                      uint8 *pMac, uint32 *pMacLen)
{
    uint32 i;

    (void)keySlot;
    (void)algId;
    (void)pData;
    (void)Len;
    if ((pMac == NULL_PTR) || (pMacLen == NULL_PTR) ||
        (*pMacLen < CRYPTO_AES_CMAC_LEN)) {
        return E_NOT_OK;
    }
    ++g_mockMacCalls;
    for (i = 0U; i < CRYPTO_AES_CMAC_LEN; ++i) {
        pMac[i] = 0x5AU;
    }
    *pMacLen = CRYPTO_AES_CMAC_LEN;
    return E_OK;
}

static Std_ReturnType MockMacVerify(uint32 keySlot, uint8 algId,
                                    const uint8 *pData, uint32 Len,
                                    const uint8 *pMac, uint32 MacLen)
{
    (void)keySlot;
    (void)algId;
    (void)pData;
    (void)Len;
    (void)pMac;
    (void)MacLen;
    return E_OK;
}

static Std_ReturnType MockEncrypt(uint32 keySlot, uint8 algId,
                                  const uint8 *pIn, uint32 Len, uint8 *pOut)
{
    (void)keySlot;
    (void)algId;
    (void)pIn;
    (void)Len;
    (void)pOut;
    return E_OK;
}

static Std_ReturnType MockDecrypt(uint32 keySlot, uint8 algId,
                                  const uint8 *pIn, uint32 Len, uint8 *pOut)
{
    (void)keySlot;
    (void)algId;
    (void)pIn;
    (void)Len;
    (void)pOut;
    return E_OK;
}

static Std_ReturnType MockHash(const uint8 *pData, uint32 Len, uint8 *pHash,
                               uint32 *pHashLen)
{
    (void)pData;
    (void)Len;
    (void)pHash;
    (void)pHashLen;
    return E_OK;
}

static Std_ReturnType MockCrc32(const uint8 *pData, uint32 Len, uint32 *pCrc)
{
    (void)pData;
    (void)Len;
    if (pCrc != NULL_PTR) {
        *pCrc = 0UL;
    }
    return E_OK;
}

static Std_ReturnType MockRandom(uint8 *pBuf, uint32 Len)
{
    uint32 i;

    for (i = 0U; (pBuf != NULL_PTR) && (i < Len); ++i) {
        pBuf[i] = 0x33U;
    }
    return E_OK;
}

static const CryIf_DrvFuncType s_mockDriver = {
    MockMacGenerate, MockMacVerify, MockEncrypt, MockDecrypt,
    MockHash, MockCrc32, MockRandom
};

/*==============================================================================
 * Crypto 扩展原语
 *============================================================================*/
static void test_crypto_extended(void)
{
    uint8 ct[16];
    uint8 back[16];
    uint8 cbcOut[16];
    uint8 hmac[32];
    uint32 len;
    uint8 rand1[16];
    uint8 rand2[16];
    uint32 crc = 0U;
    uint32 i;

    TEST_BEGIN("Crypto ECB/CBC/HMAC/CRC32/Random/raw");
    Det_Init();
    KeyM_FormatStorage();
    KeyM_Init();
    Crypto_Init();
    TEST_ASSERT_EQ(E_OK, KeyM_SetKey(1U, s_key, 16U));

    TEST_ASSERT_EQ(E_OK, Crypto_AesEcbEncrypt(1U, s_aesPlain, 16U, ct));
    TEST_ASSERT_MEM(s_aesCipher, ct, 16U);
    TEST_ASSERT_EQ(E_OK, Crypto_AesEcbDecrypt(1U, ct, 16U, back));
    TEST_ASSERT_MEM(s_aesPlain, back, 16U);
    TEST_ASSERT_EQ(E_OK, Crypto_EncryptAlg(1U, CRYPTO_ALG_AES_128_ECB,
                                           s_aesPlain, 16U, ct));
    TEST_ASSERT_MEM(s_aesCipher, ct, 16U);
    TEST_ASSERT_EQ(E_OK, Crypto_DecryptAlg(1U, CRYPTO_ALG_AES_128_ECB,
                                           ct, 16U, back));
    TEST_ASSERT_MEM(s_aesPlain, back, 16U);
    TEST_ASSERT_EQ(E_NOT_OK, Crypto_AesEcbEncrypt(1U, s_aesPlain, 15U, ct));

    TEST_ASSERT_EQ(E_OK, Crypto_AesCbcEncrypt(1U, s_cbcIv, s_cbcPlain, 16U,
                                              cbcOut));
    TEST_ASSERT_MEM(s_cbcCipher, cbcOut, 16U);
    TEST_ASSERT_EQ(E_OK, Crypto_AesCbcDecrypt(1U, s_cbcIv, cbcOut, 16U, back));
    TEST_ASSERT_MEM(s_cbcPlain, back, 16U);
    TEST_ASSERT_EQ(E_OK, Crypto_EncryptAlg(1U, CRYPTO_ALG_AES_128_CBC,
                                           s_aesPlain, 16U, ct));
    TEST_ASSERT_EQ(E_OK, Crypto_DecryptAlg(1U, CRYPTO_ALG_AES_128_CBC,
                                           ct, 16U, back));
    TEST_ASSERT_MEM(s_aesPlain, back, 16U);

    len = 32U;
    TEST_ASSERT_EQ(E_OK, Crypto_HmacSha256(1U, (const uint8 *)"Hi There",
                                           8U, hmac, &len));
    TEST_ASSERT_EQ(32U, len);
    TEST_ASSERT_MEM(s_hmac, hmac, 32U);
    TEST_ASSERT_EQ(E_OK, Crypto_MacVerifyAlg(1U, CRYPTO_ALG_HMAC_SHA256,
                                             (const uint8 *)"Hi There", 8U,
                                             hmac, 32U));
    hmac[0] = (uint8)(hmac[0] ^ 0x01U);
    TEST_ASSERT_EQ(E_NOT_OK, Crypto_MacVerifyAlg(1U, CRYPTO_ALG_HMAC_SHA256,
                                                 (const uint8 *)"Hi There",
                                                 8U, hmac, 32U));
    len = 16U;
    TEST_ASSERT_EQ(E_NOT_OK, Crypto_HmacSha256(1U, (const uint8 *)"Hi There",
                                               8U, hmac, &len));

    TEST_ASSERT_EQ(E_OK, Crypto_Crc32((const uint8 *)"123456789", 9U, &crc));
    TEST_ASSERT_EQ(0xCBF43926UL, crc);

    TEST_ASSERT_EQ(E_OK, Crypto_RandomGenerate(rand1, 16U));
    TEST_ASSERT_EQ(E_OK, Crypto_RandomGenerate(rand2, 16U));
    TEST_ASSERT(memcmp(rand1, rand2, 16U) != 0);
    for (i = 0U; i < 16U; ++i) {
        TEST_ASSERT((rand1[i] != 0U) || (rand2[i] != 0U));
    }

    Crypto_Aes128EncryptBlockRaw(s_key, s_aesPlain, ct);
    TEST_ASSERT_MEM(s_aesCipher, ct, 16U);
    Crypto_Aes128DecryptBlockRaw(s_key, ct, back);
    TEST_ASSERT_MEM(s_aesPlain, back, 16U);

    TEST_ASSERT_EQ(E_NOT_OK, Crypto_MacGenerateAlg(1U, 0x55U,
                                                   s_msg16, 16U, hmac, &len));
    TEST_ASSERT_EQ(E_NOT_OK, Crypto_EncryptAlg(1U, 0x55U,
                                               s_aesPlain, 16U, ct));
}

/*==============================================================================
 * KeyM 生命周期
 *============================================================================*/
static void test_keym_extended(void)
{
    uint8 keyA[16];
    uint8 keyB[16];
    uint8 keyC[16];
    uint8 keyD[16];
    uint8 keyE[16];
    uint8 keyR[16];
    uint8 seed[8] = { 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U };
    uint8 out[16];
    uint8 derived[16];
    uint8 expected[16];
    uint8 garbage[KEYM_NV_BLOCK_SIZE];
    uint8 raw[KEYM_NV_BLOCK_SIZE];
    uint32 len;
    uint32 macLen;
    uint32 i;
    uint8 status = 0xFFU;
    boolean plainSeen = FALSE;
    KeyM_KeyConfigType cfg;
    KeyM_StatisticsType stats;

    TEST_BEGIN("KeyM encrypted NV / atomic update / access / derive / erase");
    for (i = 0U; i < 16U; ++i) {
        keyA[i] = (uint8)(0x10U + i);
        keyB[i] = (uint8)(0x20U + i);
        keyC[i] = (uint8)(0x30U + i);
        keyD[i] = (uint8)(0x40U + i);
        keyE[i] = (uint8)(0x50U + i);
        keyR[i] = (uint8)(0x60U + i);
    }
    Det_Init();
    KeyM_FormatStorage();
    KeyM_Init();
    Crypto_Init();

    len = 16U;
    TEST_ASSERT_EQ(E_NOT_OK, KeyM_GetKey(1U, out, &len));
    TEST_ASSERT_EQ(E_OK, KeyM_GetKeyStatus(1U, &status));
    TEST_ASSERT_EQ(KEYM_STATUS_INVALID, status);

    TEST_ASSERT_EQ(E_OK, KeyM_SetKey(1U, keyA, 16U));
    len = 16U;
    TEST_ASSERT_EQ(E_OK, KeyM_GetKey(1U, out, &len));
    TEST_ASSERT_MEM(keyA, out, 16U);
    TEST_ASSERT_EQ(E_OK, KeyM_GetKeyStatus(1U, &status));
    TEST_ASSERT_EQ(KEYM_STATUS_VALID, status);

    /* NV 块中不得出现明文密钥字节序列。 */
    TEST_ASSERT_EQ(E_OK, KeyM_Hal_ReadBlock(
                             (uint16)(KEYM_NVM_BLOCK_BASE + 2U), raw,
                             KEYM_NV_BLOCK_SIZE));
    for (i = 0U; i <= (KEYM_NV_BLOCK_SIZE - 16U); ++i) {
        if (memcmp(&raw[i], keyA, 16U) == 0) {
            plainSeen = TRUE;
        }
    }
    TEST_ASSERT(plainSeen == FALSE);

    TEST_ASSERT_EQ(E_OK, KeyM_ReplaceKey(1U, keyB, 16U));
    len = 16U;
    TEST_ASSERT_EQ(E_OK, KeyM_GetKey(1U, out, &len));
    TEST_ASSERT_MEM(keyB, out, 16U);

    /* 掉电重启后 RAM 槽未加载，LoadKey 从 NV 解密恢复最新代。 */
    KeyM_Init();
    len = 16U;
    TEST_ASSERT_EQ(E_NOT_OK, KeyM_GetKey(1U, out, &len));
    TEST_ASSERT_EQ(E_OK, KeyM_LoadKey(1U, 0U));
    len = 16U;
    TEST_ASSERT_EQ(E_OK, KeyM_GetKey(1U, out, &len));
    TEST_ASSERT_MEM(keyB, out, 16U);
    TEST_ASSERT_EQ(E_OK, KeyM_UnloadKey(1U));
    len = 16U;
    TEST_ASSERT_EQ(E_NOT_OK, KeyM_GetKey(1U, out, &len));
    TEST_ASSERT_EQ(E_OK, KeyM_LoadKey(1U, 0U));

    /* 两代原子更新：破坏新代块后回退到旧代有效密钥。 */
    TEST_ASSERT_EQ(E_OK, KeyM_SetKey(2U, keyD, 16U));
    TEST_ASSERT_EQ(E_OK, KeyM_ReplaceKey(2U, keyE, 16U));
    for (i = 0U; i < KEYM_NV_BLOCK_SIZE; ++i) {
        garbage[i] = 0xAAU;
    }
    TEST_ASSERT_EQ(E_OK, KeyM_Hal_WriteBlock(
                             (uint16)(KEYM_NVM_BLOCK_BASE + 5U), garbage,
                             KEYM_NV_BLOCK_SIZE));
    KeyM_Init();
    TEST_ASSERT_EQ(E_OK, KeyM_LoadKey(2U, 0U));
    len = 16U;
    TEST_ASSERT_EQ(E_OK, KeyM_GetKey(2U, out, &len));
    TEST_ASSERT_MEM(keyD, out, 16U);

    /* 一次性根密钥与访问掩码限制。 */
    TEST_ASSERT_EQ(E_OK, KeyM_SetKey(6U, keyC, 16U));
    TEST_ASSERT_EQ(E_OK, KeyM_GetKeyConfig(6U, &cfg));
    TEST_ASSERT(cfg.writeOnce == TRUE);
    TEST_ASSERT_EQ(0x03U, cfg.accessMask);
    KeyM_Init();
    TEST_ASSERT_EQ(E_NOT_OK, KeyM_LoadKey(6U, 2U));
    TEST_ASSERT_EQ(E_OK, KeyM_LoadKey(6U, 1U));
    len = 16U;
    TEST_ASSERT_EQ(E_OK, KeyM_GetKey(6U, out, &len));
    TEST_ASSERT_MEM(keyC, out, 16U);
    TEST_ASSERT_EQ(E_NOT_OK, KeyM_SetKey(6U, keyD, 16U));
    TEST_ASSERT_EQ(E_NOT_OK, KeyM_ReplaceKey(6U, keyD, 16U));

    /* 密钥派生 derived = CMAC(root, seed)。 */
    TEST_ASSERT_EQ(E_OK, KeyM_SetKey(0U, keyR, 16U));
    TEST_ASSERT_EQ(E_OK, KeyM_DeriveKey(0U, 3U, seed, 8U));
    len = 16U;
    TEST_ASSERT_EQ(E_OK, KeyM_GetKey(3U, derived, &len));
    macLen = 16U;
    TEST_ASSERT_EQ(E_OK, Crypto_MacGenerateAlg(0U, CRYPTO_ALG_AES_CMAC_128,
                                               seed, 8U, expected, &macLen));
    TEST_ASSERT_MEM(expected, derived, 16U);

    /* 派生密钥掉电可恢复，擦除后不可恢复且 RAM 槽清零。 */
    KeyM_Init();
    TEST_ASSERT_EQ(E_OK, KeyM_LoadKey(3U, 0U));
    len = 16U;
    TEST_ASSERT_EQ(E_OK, KeyM_GetKey(3U, out, &len));
    TEST_ASSERT_MEM(expected, out, 16U);
    TEST_ASSERT_EQ(E_OK, KeyM_EraseKey(3U));
    len = 16U;
    TEST_ASSERT_EQ(E_NOT_OK, KeyM_GetKey(3U, out, &len));
    KeyM_Init();
    TEST_ASSERT_EQ(E_NOT_OK, KeyM_LoadKey(3U, 0U));

    TEST_ASSERT_EQ(E_OK, KeyM_GetStatistics(&stats));
    TEST_ASSERT(stats.Updates >= 4U);
    TEST_ASSERT(stats.Loads >= 4U);
    TEST_ASSERT(stats.Derives == 1U);
    TEST_ASSERT(stats.Erases == 1U);
    TEST_ASSERT(stats.AccessDenied >= 2U);
    TEST_ASSERT_EQ(E_OK, KeyM_LoadKey(1U, 0U));
    TEST_ASSERT_EQ(E_OK, KeyM_UpdateKey(1U));
    TEST_ASSERT_EQ(E_NOT_OK, KeyM_UpdateKey(99U));
    KeyM_FormatStorage();
}

/*==============================================================================
 * CryIf / Csm 服务层与异步
 *============================================================================*/
static void test_cryif_csm_extended(void)
{
    uint8 mac[16];
    uint8 fullMac[32];
    uint8 digest[32];
    uint8 hash4[4];
    uint8 plain[32];
    uint8 cipher[32];
    uint8 back[32];
    uint8 plain8[8];
    uint8 cipher8[8];
    uint8 out8[8];
    uint8 amac[16];
    uint8 iv[16];
    uint8 expectedCbc[32];
    uint32 len;
    uint32 fullLen;
    uint32 crc = 0U;
    uint32 i;
    uint32 digestLen;
    boolean valid = TRUE;
    Csm_ServiceConfigType cfg;

    TEST_BEGIN("CryIf routing / async / Csm service config / algorithms");
    Det_Init();
    KeyM_FormatStorage();
    KeyM_Init();
    Crypto_Init();
    CryIf_Init();
    Csm_Init();
    TEST_ASSERT_EQ(E_OK, KeyM_SetKey(1U, s_key, 16U));

    TEST_ASSERT_EQ(E_OK, Csm_GetServiceConfig(CSM_SERVICE_SECOC_CMAC, &cfg));
    TEST_ASSERT_EQ((long long)CSM_SERVICE_SECOC_CMAC, cfg.serviceId);
    TEST_ASSERT_EQ((long long)CRYIF_ALG_AES_CMAC_128, cfg.algId);
    TEST_ASSERT_EQ(16U, cfg.macLen);
    TEST_ASSERT(cfg.accessAllowed == TRUE);
    TEST_ASSERT_EQ(E_NOT_OK, Csm_GetServiceConfig((Csm_ServiceIdType)8U,
                                                  &cfg));

    TEST_ASSERT_EQ(E_OK, Csm_GenerateMac(CSM_SERVICE_SECOC_CMAC, s_msg16,
                                         16U, mac));
    TEST_ASSERT_MEM(s_mac16, mac, 16U);
    TEST_ASSERT_EQ(CSM_JOB_OK, Csm_GetJobStatus(0U));
    TEST_ASSERT_EQ(E_OK, Csm_VerifyMac(CSM_SERVICE_SECOC_CMAC, s_msg16, 16U,
                                       mac, &valid));
    TEST_ASSERT(valid == TRUE);
    mac[3] = (uint8)(mac[3] ^ 0xFFU);
    TEST_ASSERT_EQ(E_OK, Csm_VerifyMac(CSM_SERVICE_SECOC_CMAC, s_msg16, 16U,
                                       mac, &valid));
    TEST_ASSERT(valid == FALSE);
    TEST_ASSERT_EQ(E_NOT_OK, Csm_VerifyMac((Csm_ServiceIdType)4U, s_msg16,
                                           16U, mac, &valid));
    TEST_ASSERT_EQ(E_NOT_OK, Csm_GenerateMac((Csm_ServiceIdType)4U, s_msg16,
                                             16U, mac));

    TEST_ASSERT_EQ(E_OK, Csm_CalculateHash(CSM_SERVICE_DIAG_SECURITY,
                                           (const uint8 *)"abc", 3U, digest));
    TEST_ASSERT_MEM(s_shaAbc, digest, 32U);
    TEST_ASSERT_EQ(E_OK, Csm_CalculateHash(CSM_SERVICE_E2E_CRC,
                                           (const uint8 *)"123456789", 9U,
                                           hash4));
    TEST_ASSERT_EQ(0xCBU, hash4[0]);
    TEST_ASSERT_EQ(0xF4U, hash4[1]);
    TEST_ASSERT_EQ(0x39U, hash4[2]);
    TEST_ASSERT_EQ(0x26U, hash4[3]);
    TEST_ASSERT_EQ(E_OK, Csm_Crc32((const uint8 *)"123456789", 9U, &crc));
    TEST_ASSERT_EQ(0xCBF43926UL, crc);

    for (i = 0U; i < 32U; ++i) {
        plain[i] = (uint8)(i * 3U + 1U);
    }
    for (i = 0U; i < 16U; ++i) {
        iv[i] = 0U;
    }
    iv[3] = 1U;
    TEST_ASSERT_EQ(E_OK, Crypto_AesCbcEncrypt(1U, iv, plain, 32U, expectedCbc));
    TEST_ASSERT_EQ(E_OK, Csm_EncryptData(CSM_SERVICE_OTA_AES_CBC, plain, 32U,
                                         cipher));
    TEST_ASSERT_MEM(expectedCbc, cipher, 32U);
    TEST_ASSERT_EQ(E_OK, Csm_DecryptData(CSM_SERVICE_OTA_AES_CBC, cipher, 32U,
                                         back));
    TEST_ASSERT_MEM(plain, back, 32U);
    TEST_ASSERT_EQ(E_NOT_OK, Csm_EncryptData(CSM_SERVICE_OTA_AES_CBC, plain,
                                             17U, cipher));

    for (i = 0U; i < 8U; ++i) {
        plain8[i] = (uint8)(0x10U + i);
    }
    TEST_ASSERT_EQ(E_OK, CryIf_AsyncMacGenerate(2U, 1U, s_msg16, 16U, amac));
    TEST_ASSERT_EQ(CRYIF_JOB_BUSY, CryIf_GetJobStatus(2U));
    TEST_ASSERT_EQ(E_NOT_OK, CryIf_GetJobResult(2U));
    TEST_ASSERT_EQ(E_NOT_OK, CryIf_AsyncMacGenerate(2U, 1U, s_msg16, 16U,
                                                    amac));
    CryIf_MainFunction();
    TEST_ASSERT_EQ(CRYIF_JOB_OK, CryIf_GetJobStatus(2U));
    TEST_ASSERT_EQ(E_OK, CryIf_GetJobResult(2U));
    TEST_ASSERT_MEM(s_mac16, amac, 16U);

    TEST_ASSERT_EQ(E_OK, CryIf_AsyncEncrypt(4U, 1U, CRYIF_ALG_AES_128_CTR,
                                            plain8, 8U, cipher8));
    TEST_ASSERT_EQ(CRYIF_JOB_BUSY, CryIf_GetJobStatus(4U));
    CryIf_MainFunction();
    TEST_ASSERT_EQ(CRYIF_JOB_OK, CryIf_GetJobStatus(4U));
    TEST_ASSERT_EQ(E_OK, CryIf_AsyncDecrypt(5U, 1U, CRYIF_ALG_AES_128_CTR,
                                            cipher8, 8U, out8));
    CryIf_MainFunction();
    TEST_ASSERT_EQ(E_OK, CryIf_GetJobResult(5U));
    TEST_ASSERT_MEM(plain8, out8, 8U);

    digestLen = 32U;
    TEST_ASSERT_EQ(E_OK, CryIf_AsyncHash(8U, 1U, (const uint8 *)"abc", 3U,
                                         digest, &digestLen));
    CryIf_MainFunction();
    TEST_ASSERT_EQ(E_OK, CryIf_GetJobResult(8U));
    TEST_ASSERT_EQ(32U, digestLen);
    TEST_ASSERT_MEM(s_shaAbc, digest, 32U);

    TEST_ASSERT_EQ(E_OK, CryIf_HashCalculate((const uint8 *)"abc", 3U,
                                             digest));
    TEST_ASSERT_MEM(s_shaAbc, digest, 32U);
    TEST_ASSERT_EQ(E_OK, CryIf_Crc32((const uint8 *)"123456789", 9U, &crc));
    TEST_ASSERT_EQ(0xCBF43926UL, crc);

    /* 多驱动共存与路由切换。 */
    g_mockMacCalls = 0U;
    TEST_ASSERT_EQ(E_OK, CryIf_RegisterDriver(1U, &s_mockDriver));
    TEST_ASSERT_EQ(E_OK, CryIf_SetKeyRoute(1U, 1U, 9U, CRYIF_ALG_AES_CMAC_128));
    len = 16U;
    TEST_ASSERT_EQ(E_OK, CryIf_MacGenerate(0U, 1U, s_msg16, 16U, mac, &len));
    TEST_ASSERT_EQ(1U, g_mockMacCalls);
    TEST_ASSERT_EQ((long long)0x5AU, mac[0]);
    TEST_ASSERT_EQ(E_OK, CryIf_SetKeyRoute(1U, 0U, 1U, CRYIF_ALG_ANY));
    len = 16U;
    TEST_ASSERT_EQ(E_OK, CryIf_MacGenerate(0U, 1U, s_msg16, 16U, mac, &len));
    TEST_ASSERT_MEM(s_mac16, mac, 16U);
    TEST_ASSERT_EQ(E_NOT_OK, CryIf_RegisterDriver(1U, NULL_PTR));
    TEST_ASSERT_EQ(E_NOT_OK, CryIf_SetKeyRoute(99U, 0U, 0U, CRYIF_ALG_ANY));
    TEST_ASSERT_EQ(E_NOT_OK, CryIf_SetKeyRoute(1U, 5U, 1U, CRYIF_ALG_ANY));

    fullLen = 32U;
    TEST_ASSERT_EQ(E_OK, Crypto_MacGenerateAlg(1U, CRYPTO_ALG_HMAC_SHA256,
                                               s_msg16, 16U, fullMac,
                                               &fullLen));
    TEST_ASSERT_EQ(32U, fullLen);
    TEST_ASSERT_EQ(E_OK, Csm_GenerateMac(CSM_SERVICE_SECOC_CMAC, s_msg16,
                                         16U, mac));
    TEST_ASSERT_MEM(s_mac16, mac, 16U);
}

/*==============================================================================
 * Fvm 扩展
 *============================================================================*/
static void test_fvm_extended(void)
{
    Fvm_CheckResultType result = FVM_CHECK_DISABLED;
    Fvm_ConfigType cfg;
    Fvm_ConfigType gotCfg;
    Fvm_StatisticsType stats;
    uint32 value;
    uint32 i;

    TEST_BEGIN("Fvm atomic increment / window / gap / overflow / config");
    Det_Init();
    g_fvmOverflowCalls = 0U;
    Fvm_Init();

    cfg.fvmId = 5U;
    cfg.len = 1U;
    cfg.initValue = 0U;
    cfg.overflowThr = 5U;
    cfg.nvmBlockId = FVM_NVM_BLOCK_ID;
    cfg.persistStep = 1U;
    TEST_ASSERT_EQ(E_OK, Fvm_SetConfig(5U, &cfg));
    TEST_ASSERT_EQ(E_OK, Fvm_GetConfig(5U, &gotCfg));
    TEST_ASSERT_EQ(1U, gotCfg.len);
    TEST_ASSERT_EQ(5UL, gotCfg.overflowThr);
    for (i = 0U; i < 5U; ++i) {
        TEST_ASSERT_EQ(E_OK, Fvm_GetAndIncrement(5U, &value));
        TEST_ASSERT_EQ(i, value);
    }
    TEST_ASSERT_EQ(1U, g_fvmOverflowCalls);
    TEST_ASSERT_EQ(E_OK, Fvm_GetAndIncrement(5U, &value));
    TEST_ASSERT_EQ(0U, value);

    TEST_ASSERT_EQ(E_OK, Fvm_CheckFreshnessValue(6U, 100U, &result));
    TEST_ASSERT_EQ((long long)FVM_CHECK_FRESH, result);
    TEST_ASSERT_EQ(E_NOT_OK, Fvm_CheckFreshnessValue(6U, 100U, &result));
    TEST_ASSERT_EQ((long long)FVM_CHECK_REPEATED, result);
    TEST_ASSERT_EQ(E_NOT_OK, Fvm_CheckFreshnessValue(6U, 60U, &result));
    TEST_ASSERT_EQ((long long)FVM_CHECK_TOO_OLD, result);
    TEST_ASSERT_EQ(E_OK, Fvm_CheckFreshnessValue(6U, 99U, &result));
    TEST_ASSERT_EQ(E_OK, Fvm_CheckFreshnessValueEx(7U, 10U, 5U, &result));
    TEST_ASSERT_EQ((long long)FVM_CHECK_FRESH, result);
    TEST_ASSERT_EQ(E_NOT_OK, Fvm_CheckFreshnessValueEx(7U, 20U, 5U,
                                                       &result));
    TEST_ASSERT_EQ((long long)FVM_CHECK_OUT_OF_GAP, result);
    TEST_ASSERT_EQ(E_OK, Fvm_CheckFreshnessValueEx(7U, 15U, 5U, &result));
    TEST_ASSERT_EQ((long long)FVM_CHECK_FRESH, result);
    TEST_ASSERT_EQ(E_NOT_OK, Fvm_CheckFreshnessValueEx(7U, 15U, 5U,
                                                       &result));
    TEST_ASSERT_EQ((long long)FVM_CHECK_REPEATED, result);

    Fvm_UpdateLocalValue(8U, 50UL);
    TEST_ASSERT_EQ(50UL, Fvm_GetLocalValue(8U));
    TEST_ASSERT_EQ(E_NOT_OK, Fvm_CheckFreshnessValue(8U, 50U, &result));
    TEST_ASSERT_EQ((long long)FVM_CHECK_REPEATED, result);
    TEST_ASSERT(Fvm_CheckFreshness(8U, 51U) == TRUE);
    TEST_ASSERT(Fvm_CheckFreshness(8U, 51U) == FALSE);
    Fvm_SyncValue(9U, 42UL);
    TEST_ASSERT_EQ(E_OK, Fvm_GetFreshnessCounter(9U, &value));
    TEST_ASSERT_EQ(42UL, value);
    TEST_ASSERT_EQ(E_OK, Fvm_GetFreshnessValue(9U, &value));
    TEST_ASSERT_EQ(42UL, value);
    TEST_ASSERT_EQ(E_OK, Fvm_GetAndIncrement(9U, &value));
    TEST_ASSERT_EQ(42UL, value);
    TEST_ASSERT_EQ(E_OK, Fvm_GetFreshnessCounter(9U, &value));
    TEST_ASSERT_EQ(43UL, value);

    TEST_ASSERT_EQ(E_OK, Fvm_GetStatistics(&stats));
    TEST_ASSERT(stats.Overflows >= 1U);
    TEST_ASSERT(stats.Checks >= 5U);
    TEST_ASSERT(stats.OutOfGap >= 1U);
    TEST_ASSERT_EQ(E_NOT_OK, Fvm_SetConfig(5U, NULL_PTR));
}

/*==============================================================================
 * Fvm 掉电持久化（真实 NvM/Fee/Ea 栈）
 *============================================================================*/
static void test_fvm_persistence(void)
{
    Fvm_ConfigType cfg;
    Fvm_StatisticsType stats;
    uint32 value = 0U;
    uint32 zero = 0U;
    uint32 i;

    TEST_BEGIN("Fvm persistence across re-init via NvM block 2");
    Det_Init();
    Fls_Init();
    Eep_Init();
    Fee_Init();
    Ea_Init();
    MemIf_Init();
    NvM_Init();

    /* 清零基线块 2，确保测试从首次上电状态开始。 */
    TEST_ASSERT_EQ(E_OK, NvM_WriteBlock(FVM_NVM_BLOCK_ID, &zero));
    for (i = 0U; i < 30U; ++i) {
        NvM_MainFunction();
    }
    Fvm_Init();
    for (i = 0U; i < 30U; ++i) {
        NvM_MainFunction();
        Fvm_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, Fvm_GetFreshnessCounter(2U, &value));
    TEST_ASSERT_EQ(0U, value);

    TEST_ASSERT_EQ(E_OK, Fvm_GetConfig(2U, &cfg));
    cfg.persistStep = 1U;
    TEST_ASSERT_EQ(E_OK, Fvm_SetConfig(2U, &cfg));
    Fvm_SyncValue(2U, 77UL);
    Fvm_MainFunction();
    for (i = 0U; i < 30U; ++i) {
        NvM_MainFunction();
        Fvm_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, Fvm_GetStatistics(&stats));
    TEST_ASSERT(stats.Persists >= 1U);

    Fvm_Init();
    for (i = 0U; i < 30U; ++i) {
        NvM_MainFunction();
        Fvm_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, Fvm_GetFreshnessCounter(2U, &value));
    TEST_ASSERT_EQ(77UL, value);
    TEST_ASSERT_EQ(E_OK, Fvm_GetStatistics(&stats));
    TEST_ASSERT(stats.Restores >= 1U);
}

/*==============================================================================
 * IdsM 规则检测与联动
 *============================================================================*/
static void test_idsm_extended(void)
{
    IdsM_MonitorConfigType mon;
    IdsM_StatisticsType stats;
    uint16 count = 0U;
    uint16 eventId = 0U;
    uint16 aggCount = 0U;
    uint8 severity = 0xFFU;
    uint8 maxSev = 0U;
    uint32 param = 0U;
    uint32 timestamp = 0U;
    boolean permitted = FALSE;
    boolean demStatus = 0U;
    uint32 i;

    TEST_BEGIN("IdsM monitor rules / Dem+Dlt+FiM / aggregation");
    Det_Init();
    Dem_Init();
    Dlt_Init();
    FiM_Init();
    IdsM_Init();
    g_idsmAlarmCalls = 0U;

    mon.maxRate = 2U;
    mon.silenceTimeout = 0U;
    mon.allowed = TRUE;
    TEST_ASSERT_EQ(E_OK, IdsM_ConfigureMonitor(1U, &mon));
    IdsM_MonitorPdu(1U, TRUE);
    IdsM_MonitorPdu(1U, TRUE);
    TEST_ASSERT_EQ(E_OK, IdsM_GetStatistics(&stats));
    TEST_ASSERT_EQ(0U, stats.RateEvents);
    IdsM_MonitorPdu(1U, TRUE);
    TEST_ASSERT_EQ(E_OK, IdsM_GetStatistics(&stats));
    TEST_ASSERT_EQ(1U, stats.RateEvents);
    TEST_ASSERT_EQ(E_OK, IdsM_GetEventCount(&count));
    TEST_ASSERT(count >= 1U);
    TEST_ASSERT_EQ(E_OK, IdsM_GetEventEx((uint16)(count - 1U), &eventId,
                                         &severity, &param, &timestamp));
    TEST_ASSERT_EQ((long long)IDSM_EVENT_ABNORMAL_RATE, eventId);
    TEST_ASSERT_EQ(1U, param);
    TEST_ASSERT_EQ((long long)IDSM_SEVERITY_MAJOR, severity);

    IdsM_MonitorPdu(20U, TRUE);
    TEST_ASSERT_EQ(E_OK, IdsM_GetStatistics(&stats));
    TEST_ASSERT_EQ(1U, stats.IllegalIdEvents);
    mon.maxRate = 10U;
    mon.allowed = FALSE;
    TEST_ASSERT_EQ(E_OK, IdsM_ConfigureMonitor(2U, &mon));
    IdsM_MonitorPdu(2U, TRUE);
    TEST_ASSERT_EQ(E_OK, IdsM_GetStatistics(&stats));
    TEST_ASSERT_EQ(2U, stats.IllegalIdEvents);

    mon.maxRate = 100U;
    mon.silenceTimeout = 3U;
    mon.allowed = TRUE;
    TEST_ASSERT_EQ(E_OK, IdsM_ConfigureMonitor(3U, &mon));
    for (i = 0U; i < 3U; ++i) {
        IdsM_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, IdsM_GetStatistics(&stats));
    TEST_ASSERT_EQ(1U, stats.BusSilentEvents);
    IdsM_MonitorPdu(3U, FALSE);
    for (i = 0U; i < 3U; ++i) {
        IdsM_MainFunction();
    }
    TEST_ASSERT_EQ(E_OK, IdsM_GetStatistics(&stats));
    TEST_ASSERT_EQ(2U, stats.BusSilentEvents);

    TEST_ASSERT_EQ(E_OK, IdsM_MonitorDiag(TRUE));
    TEST_ASSERT_EQ(E_OK, IdsM_MonitorDiag(FALSE));
    TEST_ASSERT_EQ(E_OK, IdsM_GetStatistics(&stats));
    TEST_ASSERT_EQ(1U, stats.IllegalDiagEvents);
    TEST_ASSERT(stats.CriticalEvents >= 1U);
    TEST_ASSERT(g_idsmAlarmCalls >= 1U);
    TEST_ASSERT(stats.DemReports >= 1U);
    TEST_ASSERT(stats.LogRecords >= 1U);
    TEST_ASSERT(Dlt_GetMessageCount() >= 1U);
    TEST_ASSERT_EQ(E_OK, Dem_GetEventStatus(IDSM_DEM_EVENT_SECURITY_ATTACK,
                                            &demStatus));

    TEST_ASSERT_EQ(E_OK, IdsM_SetInhibitConfig(TRUE, 2U));
    TEST_ASSERT_EQ(E_OK, IdsM_MonitorDiag(FALSE));
    TEST_ASSERT_EQ(E_OK, IdsM_GetStatistics(&stats));
    TEST_ASSERT(stats.InhibitCalls >= 1U);
    TEST_ASSERT_EQ(E_OK, FiM_GetFunctionPermission(2U, &permitted));
    TEST_ASSERT(permitted == FALSE);
    TEST_ASSERT_EQ(E_OK, FiM_SetFunctionPermission(2U, TRUE));
    TEST_ASSERT_EQ(E_OK, IdsM_SetInhibitConfig(FALSE, 2U));

    TEST_ASSERT_EQ(E_OK, IdsM_GetAggregate(IDSM_EVENT_ILLEGAL_DIAG, &aggCount,
                                           &maxSev));
    TEST_ASSERT_EQ(2U, aggCount);
    TEST_ASSERT_EQ((long long)IDSM_SEVERITY_CRITICAL, maxSev);

    TEST_ASSERT_EQ(E_OK, IdsM_ReportEventEx(0x0200U, IDSM_SEVERITY_WARNING,
                                            0x12345678UL));
    TEST_ASSERT_EQ(E_OK, IdsM_GetEventCount(&count));
    TEST_ASSERT_EQ(E_OK, IdsM_GetEventEx((uint16)(count - 1U), &eventId,
                                         &severity, &param, &timestamp));
    TEST_ASSERT_EQ(0x0200U, eventId);
    TEST_ASSERT_EQ(0x12345678UL, param);
    TEST_ASSERT_EQ(E_NOT_OK, IdsM_ReportEventEx(0x0201U, 9U, 0U));
    TEST_ASSERT_EQ(E_NOT_OK, IdsM_ReportEventEx(IDSM_EVENT_INVALID,
                                                IDSM_SEVERITY_INFO, 0U));
}

/*==============================================================================
 * SecOC 可配置保护
 *============================================================================*/
static void test_secoc_extended(void)
{
    SecOC_PduConfigType cfg;
    SecOC_StatisticsType stats;
    PduInfoType txInfo;
    PduInfoType rxInfo;
    uint8 macFull[16] = { 0U };
    uint8 payload[8] = { 0x11U, 0x12U, 0x13U, 0x14U,
                         0x15U, 0x16U, 0x17U, 0x18U };
    uint8 payload2[2] = { 0xA1U, 0xA2U };
    uint8 frame[64];
    uint8 frame2[64];
    uint8 macInput[32];
    uint32 value;
    uint32 i;

    TEST_BEGIN("SecOC configurable freshLen/macLen/maxGap and events");
    Det_Init();
    KeyM_FormatStorage();
    KeyM_Init();
    Crypto_Init();
    KeyM_SetKey(1U, s_key, 16U);
    CryIf_Init();
    Csm_Init();
    Fvm_Init();
    IdsM_Init();
    SecOC_Init();
    Can_Init();
    TEST_ASSERT_EQ(CAN_OK, Can_SetControllerMode(0U, CAN_MODE_NORMAL));
    (void)CanIf_Init();
    PduR_Init();
    Com_Init();

    /* 默认 PDU 0：8 字节载荷 + 8 字节尾部超过 CAN 路由容量，发送失败计数。 */
    txInfo.SduDataPtr = payload;
    txInfo.SduMetaDataPtr = NULL_PTR;
    txInfo.SduLength = 8U;
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_Transmit(0U, &txInfo));
    TEST_ASSERT_EQ(E_OK, SecOC_GetStatistics(&stats));
    TEST_ASSERT_EQ(1U, stats.TxFailures);

    /* 自定义 1 字节新鲜度 + 4 字节 MAC，2 字节载荷可经 CAN 路由发送成功。 */
    TEST_ASSERT_EQ(E_OK, SecOC_GetPduConfig(1U, &cfg));
    cfg.freshLen = 1U;
    cfg.macLen = 4U;
    cfg.freshOffset = 0U;
    cfg.macOffset = 1U;
    cfg.freshnessPduId = 1U;
    cfg.maxFreshGap = 0xFFFFFFFFUL;
    TEST_ASSERT_EQ(E_OK, SecOC_SetPduConfig(1U, &cfg));
    txInfo.SduDataPtr = payload2;
    txInfo.SduLength = 2U;
    TEST_ASSERT_EQ(E_OK, SecOC_Transmit(1U, &txInfo));
    TEST_ASSERT_EQ(E_OK, SecOC_GetStatistics(&stats));
    TEST_ASSERT_EQ(1U, stats.TxSuccess);
    TEST_ASSERT_EQ(E_OK, Fvm_GetFreshnessCounter(1U, &value));
    TEST_ASSERT_EQ(1U, value);

    cfg.freshLen = 3U;
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_SetPduConfig(1U, &cfg));
    cfg.freshLen = 2U;
    cfg.macLen = 5U;
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_SetPduConfig(1U, &cfg));
    cfg.macLen = 8U;
    cfg.freshOffset = 2U;
    cfg.macOffset = 1U;
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_SetPduConfig(1U, &cfg));
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_GetPduConfig(99U, &cfg));
    TEST_ASSERT_EQ(E_OK, SecOC_GetPduConfig(1U, &cfg));

    /* 接收侧：2 字节新鲜度 + 8 字节 MAC + maxGap=5。 */
    TEST_ASSERT_EQ(E_OK, SecOC_GetPduConfig(5U, &cfg));
    cfg.freshLen = 2U;
    cfg.macLen = 8U;
    cfg.freshOffset = 0U;
    cfg.macOffset = 2U;
    cfg.freshnessPduId = 5U;
    cfg.maxFreshGap = 5U;
    TEST_ASSERT_EQ(E_OK, SecOC_SetPduConfig(5U, &cfg));

    for (i = 0U; i < 8U; ++i) {
        frame[i] = payload[i];
    }
    frame[8] = 0U;
    frame[9] = 10U;
    for (i = 0U; i < 8U; ++i) {
        macInput[i] = payload[i];
    }
    macInput[8] = 0U;
    macInput[9] = 10U;
    TEST_ASSERT_EQ(E_OK, Csm_SecOcGenerateMac(CSM_SERVICE_SECOC_CMAC,
                                              macInput, 10U, macFull));
    for (i = 0U; i < 8U; ++i) {
        frame[10U + i] = macFull[i];
    }
    rxInfo.SduDataPtr = frame;
    rxInfo.SduMetaDataPtr = NULL_PTR;
    rxInfo.SduLength = 18U;
    SecOC_RxIndication(5U, &rxInfo);
    TEST_ASSERT_EQ(E_OK, SecOC_VerifyStatus(5U));
    TEST_ASSERT_EQ(E_OK, SecOC_GetStatistics(&stats));
    TEST_ASSERT_EQ(1U, stats.RxAccepted);

    /* 重放同一帧。 */
    SecOC_RxIndication(5U, &rxInfo);
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_VerifyStatus(5U));
    TEST_ASSERT_EQ(1U, SecOC_GetReplayCount());

    /* 新新鲜度 12 的合法帧与篡改帧。 */
    for (i = 0U; i < 64U; ++i) {
        frame2[i] = 0U;
    }
    for (i = 0U; i < 8U; ++i) {
        frame2[i] = payload[i];
        macInput[i] = payload[i];
    }
    frame2[8] = 0U;
    frame2[9] = 12U;
    macInput[8] = 0U;
    macInput[9] = 12U;
    TEST_ASSERT_EQ(E_OK, Csm_SecOcGenerateMac(CSM_SERVICE_SECOC_CMAC,
                                              macInput, 10U, macFull));
    for (i = 0U; i < 8U; ++i) {
        frame2[10U + i] = macFull[i];
    }
    frame2[0] = (uint8)(frame2[0] ^ 0x01U);
    rxInfo.SduDataPtr = frame2;
    rxInfo.SduLength = 18U;
    SecOC_RxIndication(5U, &rxInfo);
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_VerifyStatus(5U));
    TEST_ASSERT_EQ(1U, SecOC_GetAuthFailureCount());
    frame2[0] = (uint8)(frame2[0] ^ 0x01U);
    SecOC_RxIndication(5U, &rxInfo);
    TEST_ASSERT_EQ(E_OK, SecOC_VerifyStatus(5U));

    /* 新鲜度前向差超 maxGap。 */
    for (i = 0U; i < 8U; ++i) {
        macInput[i] = payload[i];
    }
    macInput[8] = 0U;
    macInput[9] = 20U;
    frame2[8] = 0U;
    frame2[9] = 20U;
    TEST_ASSERT_EQ(E_OK, Csm_SecOcGenerateMac(CSM_SERVICE_SECOC_CMAC,
                                              macInput, 10U, macFull));
    for (i = 0U; i < 8U; ++i) {
        frame2[10U + i] = macFull[i];
    }
    SecOC_RxIndication(5U, &rxInfo);
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_VerifyStatus(5U));
    TEST_ASSERT_EQ(2U, SecOC_GetReplayCount());

    TEST_ASSERT_EQ(E_OK, SecOC_GetStatistics(&stats));
    TEST_ASSERT(stats.MacFailures == 1U);
    TEST_ASSERT(stats.FreshFailures == 2U);
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_Transmit(99U, &txInfo));
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_Transmit(1U, NULL_PTR));
    SecOC_DeInit();
    TEST_ASSERT_EQ(E_NOT_OK, SecOC_VerifyStatus(5U));
    SecOC_Init();
}

/*==============================================================================
 * E2E Profile 03/05 与状态机
 *============================================================================*/
static void test_e2e_extended(void)
{
    E2E_ConfigType cfg;
    E2E_ConfigType got;
    uint8 frame[32];
    uint8 frame2[32];
    uint8 frameSave[32];
    uint8 frame5[32];
    uint32 ctr5 = 5U;
    uint32 i;

    TEST_BEGIN("E2E Profile03/05 state machine / lost count / errors");
    Det_Init();
    KeyM_FormatStorage();
    KeyM_Init();
    Crypto_Init();
    KeyM_SetKey(1U, s_key, 16U);
    CryIf_Init();
    Csm_Init();
    E2E_Init();

    cfg.profile = E2E_PROFILE_03;
    cfg.dataLen = 24U;
    cfg.maxLostCnt = 3U;
    cfg.crcPoly = 0UL;
    TEST_ASSERT_EQ(E_OK, E2E_SetConfig(0U, &cfg));
    TEST_ASSERT_EQ(E_OK, E2E_GetConfig(0U, &got));
    TEST_ASSERT_EQ((long long)E2E_PROFILE_03, got.profile);
    TEST_ASSERT_EQ(24U, got.dataLen);
    for (i = 0U; i < 24U; ++i) {
        frame[i] = (uint8)(0xA0U + i);
    }
    TEST_ASSERT_EQ(E_OK, E2E_ProtectState(0U, frame));
    TEST_ASSERT_EQ(0x00U, frame[0]);
    TEST_ASSERT_EQ(0x03U, frame[1]);
    TEST_ASSERT_EQ(0U, frame[2]);
    TEST_ASSERT_EQ(E2E_STATUS_OK, E2E_CheckState(0U, frame));
    TEST_ASSERT(E2E_GetOkState(0U) == TRUE);
    TEST_ASSERT_EQ(E2E_STATUS_REPEATED, E2E_CheckState(0U, frame));
    TEST_ASSERT_EQ(E_OK, E2E_ProtectState(0U, frame));
    TEST_ASSERT_EQ(1U, frame[5]);
    TEST_ASSERT_EQ(E2E_STATUS_OK, E2E_CheckState(0U, frame));
    TEST_ASSERT_EQ(0UL, E2E_GetLostCount(0U));

    /* 制造跳变 5：从 rxCounter=1 到 5，差值 4 > maxLostCnt=3。 */
    for (i = 0U; i < 24U; ++i) {
        frame5[i] = (uint8)(0xA0U + i);
    }
    TEST_ASSERT_EQ(E_OK, E2E_ProtectEx(E2E_PROFILE_03, frame5, 24U, &ctr5));
    TEST_ASSERT_EQ(E2E_STATUS_LOST, E2E_CheckState(0U, frame5));
    TEST_ASSERT(E2E_GetOkState(0U) == FALSE);
    TEST_ASSERT_EQ(4UL, E2E_GetLostCount(0U));

    /* 随后的正常连续帧恢复状态。 */
    TEST_ASSERT_EQ(E_OK, E2E_ProtectState(0U, frame));
    TEST_ASSERT_EQ(2U, frame[5]);
    TEST_ASSERT_EQ(E2E_STATUS_OK, E2E_CheckState(0U, frame));
    TEST_ASSERT(E2E_GetOkState(0U) == TRUE);
    TEST_ASSERT_EQ(0UL, E2E_GetLostCount(0U));

    for (i = 0U; i < 24U; ++i) {
        frameSave[i] = frame[i];
    }
    frameSave[10] = (uint8)(frameSave[10] ^ 0x01U);
    TEST_ASSERT_EQ(E2E_STATUS_ERROR, E2E_CheckState(0U, frameSave));
    TEST_ASSERT(E2E_GetOkState(0U) == FALSE);
    TEST_ASSERT_EQ(E_OK, E2E_ProtectState(0U, frame));
    TEST_ASSERT_EQ(E2E_STATUS_OK, E2E_CheckState(0U, frame));
    TEST_ASSERT(E2E_GetOkState(0U) == TRUE);

    /* Profile 05：16 位计数器 + CMAC16。 */
    cfg.profile = E2E_PROFILE_05;
    cfg.dataLen = 28U;
    cfg.maxLostCnt = 2U;
    cfg.crcPoly = 0UL;
    TEST_ASSERT_EQ(E_OK, E2E_SetConfig(1U, &cfg));
    for (i = 0U; i < 28U; ++i) {
        frame[0U + i] = 0U;
        frame2[i] = (uint8)(0x40U + i);
    }
    for (i = 0U; i < 28U; ++i) {
        frame2[i] = (uint8)(0x40U + i);
    }
    TEST_ASSERT_EQ(E_OK, E2E_ProtectState(1U, frame2));
    TEST_ASSERT_EQ(0x00U, frame2[0]);
    TEST_ASSERT_EQ(0x05U, frame2[1]);
    TEST_ASSERT_EQ(E2E_STATUS_OK, E2E_CheckState(1U, frame2));
    TEST_ASSERT(E2E_GetOkState(1U) == TRUE);
    for (i = 0U; i < 28U; ++i) {
        frame[i] = frame2[i];
    }
    frame[20] = (uint8)(frame[20] ^ 0x01U);
    TEST_ASSERT_EQ(E2E_STATUS_ERROR, E2E_CheckState(1U, frame));
    TEST_ASSERT(E2E_GetOkState(1U) == FALSE);
    TEST_ASSERT_EQ(E_OK, E2E_ProtectState(1U, frame2));
    TEST_ASSERT_EQ(E2E_STATUS_OK, E2E_CheckState(1U, frame2));
    TEST_ASSERT(E2E_GetOkState(1U) == TRUE);

    cfg.profile = E2E_PROFILE_05;
    cfg.dataLen = 19U;
    TEST_ASSERT_EQ(E_NOT_OK, E2E_SetConfig(1U, &cfg));
    cfg.profile = 9U;
    cfg.dataLen = 24U;
    TEST_ASSERT_EQ(E_NOT_OK, E2E_SetConfig(1U, &cfg));
    TEST_ASSERT_EQ(E_NOT_OK, E2E_SetConfig(8U, &cfg));
    TEST_ASSERT_EQ(E_NOT_OK, E2E_GetConfig(8U, &got));
    TEST_ASSERT(E2E_GetOkState(8U) == FALSE);
    TEST_ASSERT_EQ(0UL, E2E_GetLostCount(8U));
}

/**
 * @brief  安全与加密栈主机测试入口。
 */
void run_crypto_stack_tests(void)
{
    test_crypto_extended();
    test_keym_extended();
    test_cryif_csm_extended();
    test_fvm_extended();
    test_fvm_persistence();
    test_idsm_extended();
    test_secoc_extended();
    test_e2e_extended();
}
