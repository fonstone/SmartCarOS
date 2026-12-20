/**
 * @file    Crypto.c
 * @brief   Crypto 实现：AES-128、AES-CMAC（RFC 4493）、SHA-256 与 CTR 加解密。
 *
 * 全部为可移植 C99 软件实现，不使用动态内存与操作系统接口。
 */

#include "Crypto.h"
#include "KeyM.h"
#include "Det.h"

#define CRYPTO_AES_ROUNDS       ((uint8)10U)
#define CRYPTO_AES_RK_LEN       ((uint16)176U)
#define CRYPTO_SHA_BLOCK_LEN    ((uint32)64U)
#define CRYPTO_SHA_DIGEST_WORDS ((uint8)8U)

/*==============================================================================
 * 常量表
 *============================================================================*/
#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/* FIPS-197 S 盒。 */
static const uint8 Crypto_Sbox[256] = {
    0x63U, 0x7CU, 0x77U, 0x7BU, 0xF2U, 0x6BU, 0x6FU, 0xC5U,
    0x30U, 0x01U, 0x67U, 0x2BU, 0xFEU, 0xD7U, 0xABU, 0x76U,
    0xCAU, 0x82U, 0xC9U, 0x7DU, 0xFAU, 0x59U, 0x47U, 0xF0U,
    0xADU, 0xD4U, 0xA2U, 0xAFU, 0x9CU, 0xA4U, 0x72U, 0xC0U,
    0xB7U, 0xFDU, 0x93U, 0x26U, 0x36U, 0x3FU, 0xF7U, 0xCCU,
    0x34U, 0xA5U, 0xE5U, 0xF1U, 0x71U, 0xD8U, 0x31U, 0x15U,
    0x04U, 0xC7U, 0x23U, 0xC3U, 0x18U, 0x96U, 0x05U, 0x9AU,
    0x07U, 0x12U, 0x80U, 0xE2U, 0xEBU, 0x27U, 0xB2U, 0x75U,
    0x09U, 0x83U, 0x2CU, 0x1AU, 0x1BU, 0x6EU, 0x5AU, 0xA0U,
    0x52U, 0x3BU, 0xD6U, 0xB3U, 0x29U, 0xE3U, 0x2FU, 0x84U,
    0x53U, 0xD1U, 0x00U, 0xEDU, 0x20U, 0xFCU, 0xB1U, 0x5BU,
    0x6AU, 0xCBU, 0xBEU, 0x39U, 0x4AU, 0x4CU, 0x58U, 0xCFU,
    0xD0U, 0xEFU, 0xAAU, 0xFBU, 0x43U, 0x4DU, 0x33U, 0x85U,
    0x45U, 0xF9U, 0x02U, 0x7FU, 0x50U, 0x3CU, 0x9FU, 0xA8U,
    0x51U, 0xA3U, 0x40U, 0x8FU, 0x92U, 0x9DU, 0x38U, 0xF5U,
    0xBCU, 0xB6U, 0xDAU, 0x21U, 0x10U, 0xFFU, 0xF3U, 0xD2U,
    0xCDU, 0x0CU, 0x13U, 0xECU, 0x5FU, 0x97U, 0x44U, 0x17U,
    0xC4U, 0xA7U, 0x7EU, 0x3DU, 0x64U, 0x5DU, 0x19U, 0x73U,
    0x60U, 0x81U, 0x4FU, 0xDCU, 0x22U, 0x2AU, 0x90U, 0x88U,
    0x46U, 0xEEU, 0xB8U, 0x14U, 0xDEU, 0x5EU, 0x0BU, 0xDBU,
    0xE0U, 0x32U, 0x3AU, 0x0AU, 0x49U, 0x06U, 0x24U, 0x5CU,
    0xC2U, 0xD3U, 0xACU, 0x62U, 0x91U, 0x95U, 0xE4U, 0x79U,
    0xE7U, 0xC8U, 0x37U, 0x6DU, 0x8DU, 0xD5U, 0x4EU, 0xA9U,
    0x6CU, 0x56U, 0xF4U, 0xEAU, 0x65U, 0x7AU, 0xAEU, 0x08U,
    0xBAU, 0x78U, 0x25U, 0x2EU, 0x1CU, 0xA6U, 0xB4U, 0xC6U,
    0xE8U, 0xDDU, 0x74U, 0x1FU, 0x4BU, 0xBDU, 0x8BU, 0x8AU,
    0x70U, 0x3EU, 0xB5U, 0x66U, 0x48U, 0x03U, 0xF6U, 0x0EU,
    0x61U, 0x35U, 0x57U, 0xB9U, 0x86U, 0xC1U, 0x1DU, 0x9EU,
    0xE1U, 0xF8U, 0x98U, 0x11U, 0x69U, 0xD9U, 0x8EU, 0x94U,
    0x9BU, 0x1EU, 0x87U, 0xE9U, 0xCEU, 0x55U, 0x28U, 0xDFU,
    0x8CU, 0xA1U, 0x89U, 0x0DU, 0xBFU, 0xE6U, 0x42U, 0x68U,
    0x41U, 0x99U, 0x2DU, 0x0FU, 0xB0U, 0x54U, 0xBBU, 0x16U
};

/* 密钥扩展轮常数。 */
static const uint8 Crypto_Rcon[11] = {
    0x00U, 0x01U, 0x02U, 0x04U, 0x08U, 0x10U,
    0x20U, 0x40U, 0x80U, 0x1BU, 0x36U
};

/* FIPS-180-4 SHA-256 轮常数。 */
static const uint32 Crypto_Sha256K[64] = {
    0x428A2F98UL, 0x71374491UL, 0xB5C0FBCFUL, 0xE9B5DBA5UL,
    0x3956C25BUL, 0x59F111F1UL, 0x923F82A4UL, 0xAB1C5ED5UL,
    0xD807AA98UL, 0x12835B01UL, 0x243185BEUL, 0x550C7DC3UL,
    0x72BE5D74UL, 0x80DEB1FEUL, 0x9BDC06A7UL, 0xC19BF174UL,
    0xE49B69C1UL, 0xEFBE4786UL, 0x0FC19DC6UL, 0x240CA1CCUL,
    0x2DE92C6FUL, 0x4A7484AAUL, 0x5CB0A9DCUL, 0x76F988DAUL,
    0x983E5152UL, 0xA831C66DUL, 0xB00327C8UL, 0xBF597FC7UL,
    0xC6E00BF3UL, 0xD5A79147UL, 0x06CA6351UL, 0x14292967UL,
    0x27B70A85UL, 0x2E1B2138UL, 0x4D2C6DFCUL, 0x53380D13UL,
    0x650A7354UL, 0x766A0ABBUL, 0x81C2C92EUL, 0x92722C85UL,
    0xA2BFE8A1UL, 0xA81A664BUL, 0xC24B8B70UL, 0xC76C51A3UL,
    0xD192E819UL, 0xD6990624UL, 0xF40E3585UL, 0x106AA070UL,
    0x19A4C116UL, 0x1E376C08UL, 0x2748774CUL, 0x34B0BCB5UL,
    0x391C0CB3UL, 0x4ED8AA4AUL, 0x5B9CCA4FUL, 0x682E6FF3UL,
    0x748F82EEUL, 0x78A5636FUL, 0x84C87814UL, 0x8CC70208UL,
    0x90BEFFFAUL, 0xA4506CEBUL, 0xBEF9A3F7UL, 0xC67178F2UL
};

/* KeyM 未配置时使用的内建默认密钥（NIST AES-128 测试密钥）。 */
static const uint8 Crypto_DefaultKey[CRYPTO_AES_KEY_LEN] = {
    0x2BU, 0x7EU, 0x15U, 0x16U, 0x28U, 0xAEU, 0xD2U, 0xA6U,
    0xABU, 0xF7U, 0x15U, 0x88U, 0x09U, 0xCFU, 0x4FU, 0x3CU
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief SHA-256 上下文。 */
typedef struct Crypto_Sha256CtxType_tag {
    uint32 state[CRYPTO_SHA_DIGEST_WORDS];
    uint32 bufferLength;
    uint64 totalBits;
    uint8  buffer[CRYPTO_SHA_BLOCK_LEN];
} Crypto_Sha256CtxType;

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static boolean Crypto_Initialized;
static uint8 Crypto_InvSbox[256];
static uint64 Crypto_RngState;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define CRYPTO_WEAK     __attribute__((weak))
#else
#define CRYPTO_WEAK
#endif

CRYPTO_WEAK boolean Crypto_Hal_GetEntropy(uint8 *buf, uint32 length)
{
    (void)buf;
    (void)length;
    return FALSE;
}

/**
 * @brief  清零缓冲区。
 */
static void Crypto_MemZero(uint8 *dst, uint32 length)
{
    uint32 i;

    for (i = 0U; i < length; ++i) {
        dst[i] = 0U;
    }
}

/**
 * @brief  拷贝缓冲区（不支持重叠）。
 */
static void Crypto_MemCopy(uint8 *dst, const uint8 *src, uint32 length)
{
    uint32 i;

    for (i = 0U; i < length; ++i) {
        dst[i] = src[i];
    }
}

/**
 * @brief  安全清零（volatile 防止编译器消除）。
 */
static void Crypto_SecureZero(volatile uint8 *dst, uint32 length)
{
    uint32 i;

    for (i = 0U; i < length; ++i) {
        dst[i] = 0U;
    }
}

/**
 * @brief  从 KeyM 取密钥，失败时回退到内建默认密钥。
 */
static void Crypto_LoadKey(uint32 keyId, uint8 key[CRYPTO_AES_KEY_LEN])
{
    uint32 keyLength = CRYPTO_AES_KEY_LEN;

    if ((KeyM_GetKey(keyId, key, &keyLength) != E_OK) ||
        (keyLength != CRYPTO_AES_KEY_LEN)) {
        Crypto_MemCopy(key, Crypto_DefaultKey, CRYPTO_AES_KEY_LEN);
    }
}

/**
 * @brief  GF(2^8) 上的 xtime：乘 2 并对 0x1B 归约。
 */
static uint8 Crypto_Xtime(uint8 value)
{
    uint8 result = (uint8)(value << 1U);

    if ((value & 0x80U) != 0U) {
        result = (uint8)(result ^ 0x1BU);
    }
    return result;
}

/**
 * @brief  GF(2^8) 乘法（用于 InvMixColumns）。
 */
static uint8 Crypto_GfMul(uint8 a, uint8 b)
{
    uint8 result = 0U;
    uint8 i;

    for (i = 0U; i < 8U; ++i) {
        if ((b & 0x01U) != 0U) {
            result = (uint8)(result ^ a);
        }
        a = Crypto_Xtime(a);
        b = (uint8)(b >> 1U);
    }
    return result;
}

/**
 * @brief  AES 字节代换 + 行移位（就地）。
 */
static void Crypto_AesSubShift(uint8 *state)
{
    uint8 temp[CRYPTO_AES_BLOCK_LEN];
    uint8 col;
    uint8 row;

    for (col = 0U; col < 4U; ++col) {
        for (row = 0U; row < 4U; ++row) {
            temp[((uint16)col * 4U) + row] =
                Crypto_Sbox[state[((((uint16)col + row) & 3U) * 4U) + row]];
        }
    }
    Crypto_MemCopy(state, temp, CRYPTO_AES_BLOCK_LEN);
}

/**
 * @brief  AES 列混合。
 */
static void Crypto_AesMixColumns(uint8 *state)
{
    uint8 col;

    for (col = 0U; col < 4U; ++col) {
        uint8 *column = &state[(uint16)col * 4U];
        uint8 a0 = column[0];
        uint8 a1 = column[1];
        uint8 a2 = column[2];
        uint8 a3 = column[3];
        uint8 all = (uint8)(a0 ^ a1 ^ a2 ^ a3);

        column[0] = (uint8)(column[0] ^ all ^ Crypto_Xtime((uint8)(a0 ^ a1)));
        column[1] = (uint8)(column[1] ^ all ^ Crypto_Xtime((uint8)(a1 ^ a2)));
        column[2] = (uint8)(column[2] ^ all ^ Crypto_Xtime((uint8)(a2 ^ a3)));
        column[3] = (uint8)(column[3] ^ all ^ Crypto_Xtime((uint8)(a3 ^ a0)));
    }
}

/**
 * @brief  轮密钥加。
 */
static void Crypto_AesAddRoundKey(uint8 *state, const uint8 *roundKey, uint8 round)
{
    uint8 i;
    const uint8 *rk = &roundKey[(uint16)round * 16U];

    for (i = 0U; i < 16U; ++i) {
        state[i] = (uint8)(state[i] ^ rk[i]);
    }
}

/**
 * @brief  AES-128 密钥扩展，输出 11 组轮密钥（176 字节）。
 */
static void Crypto_AesKeyExpand(const uint8 key[CRYPTO_AES_KEY_LEN],
                                uint8 roundKey[CRYPTO_AES_RK_LEN])
{
    uint16 i;
    uint8 rconIndex = 1U;

    for (i = 0U; i < 16U; ++i) {
        roundKey[i] = key[i];
    }

    for (i = 16U; i < 176U; i = (uint16)(i + 4U)) {
        uint8 t0 = roundKey[i - 4U];
        uint8 t1 = roundKey[i - 3U];
        uint8 t2 = roundKey[i - 2U];
        uint8 t3 = roundKey[i - 1U];

        if ((i % 16U) == 0U) {
            uint8 tmp = t0;

            t0 = (uint8)(Crypto_Sbox[t1] ^ Crypto_Rcon[rconIndex]);
            t1 = Crypto_Sbox[t2];
            t2 = Crypto_Sbox[t3];
            t3 = Crypto_Sbox[tmp];
            ++rconIndex;
        }

        roundKey[i] = (uint8)(roundKey[i - 16U] ^ t0);
        roundKey[i + 1U] = (uint8)(roundKey[i - 15U] ^ t1);
        roundKey[i + 2U] = (uint8)(roundKey[i - 14U] ^ t2);
        roundKey[i + 3U] = (uint8)(roundKey[i - 13U] ^ t3);
    }
}

/**
 * @brief  AES-128 单分组加密。
 */
static void Crypto_AesEncryptBlock(const uint8 *roundKey, const uint8 *in,
                                   uint8 *out)
{
    uint8 state[CRYPTO_AES_BLOCK_LEN];
    uint8 round;

    Crypto_MemCopy(state, in, CRYPTO_AES_BLOCK_LEN);
    Crypto_AesAddRoundKey(state, roundKey, 0U);

    for (round = 1U; round < CRYPTO_AES_ROUNDS; ++round) {
        Crypto_AesSubShift(state);
        Crypto_AesMixColumns(state);
        Crypto_AesAddRoundKey(state, roundKey, round);
    }

    Crypto_AesSubShift(state);
    Crypto_AesAddRoundKey(state, roundKey, CRYPTO_AES_ROUNDS);

    Crypto_MemCopy(out, state, CRYPTO_AES_BLOCK_LEN);
}

/**
 * @brief  AES 逆列混合。
 */
static void Crypto_AesInvMixColumns(uint8 *state)
{
    uint8 col;

    for (col = 0U; col < 4U; ++col) {
        uint8 *column = &state[(uint16)col * 4U];
        uint8 a0 = column[0];
        uint8 a1 = column[1];
        uint8 a2 = column[2];
        uint8 a3 = column[3];

        column[0] = (uint8)(Crypto_GfMul(a0, 0x0EU) ^
                            Crypto_GfMul(a1, 0x0BU) ^
                            Crypto_GfMul(a2, 0x0DU) ^
                            Crypto_GfMul(a3, 0x09U));
        column[1] = (uint8)(Crypto_GfMul(a0, 0x09U) ^
                            Crypto_GfMul(a1, 0x0EU) ^
                            Crypto_GfMul(a2, 0x0BU) ^
                            Crypto_GfMul(a3, 0x0DU));
        column[2] = (uint8)(Crypto_GfMul(a0, 0x0DU) ^
                            Crypto_GfMul(a1, 0x09U) ^
                            Crypto_GfMul(a2, 0x0EU) ^
                            Crypto_GfMul(a3, 0x0BU));
        column[3] = (uint8)(Crypto_GfMul(a0, 0x0BU) ^
                            Crypto_GfMul(a1, 0x0DU) ^
                            Crypto_GfMul(a2, 0x09U) ^
                            Crypto_GfMul(a3, 0x0EU));
    }
}

/**
 * @brief  AES 逆行移位 + 逆字节代换（就地）。
 */
static void Crypto_AesInvSubShift(uint8 *state)
{
    uint8 temp[CRYPTO_AES_BLOCK_LEN];
    uint8 col;
    uint8 row;

    for (col = 0U; col < 4U; ++col) {
        for (row = 0U; row < 4U; ++row) {
            temp[((uint16)col * 4U) + row] =
                Crypto_InvSbox[state[((((uint16)col + 4U - row) & 3U) * 4U) +
                                     row]];
        }
    }
    Crypto_MemCopy(state, temp, CRYPTO_AES_BLOCK_LEN);
}

/**
 * @brief  AES-128 单分组解密。
 */
static void Crypto_AesDecryptBlock(const uint8 *roundKey, const uint8 *in,
                                   uint8 *out)
{
    uint8 state[CRYPTO_AES_BLOCK_LEN];
    uint8 round;

    Crypto_MemCopy(state, in, CRYPTO_AES_BLOCK_LEN);
    Crypto_AesAddRoundKey(state, roundKey, CRYPTO_AES_ROUNDS);

    for (round = (uint8)(CRYPTO_AES_ROUNDS - 1U); round > 0U; --round) {
        Crypto_AesInvSubShift(state);
        Crypto_AesAddRoundKey(state, roundKey, round);
        Crypto_AesInvMixColumns(state);
    }

    Crypto_AesInvSubShift(state);
    Crypto_AesAddRoundKey(state, roundKey, 0U);

    Crypto_MemCopy(out, state, CRYPTO_AES_BLOCK_LEN);
}

/**
 * @brief  CMAC 子密钥派生：左移 1 位，溢出时异或 0x87。
 */
static void Crypto_CmacDbl(const uint8 in[CRYPTO_AES_BLOCK_LEN],
                           uint8 out[CRYPTO_AES_BLOCK_LEN])
{
    uint8 i;
    uint8 carry = (uint8)(in[0] >> 7U);

    for (i = 0U; i < 15U; ++i) {
        out[i] = (uint8)((uint8)(in[i] << 1U) | (uint8)(in[i + 1U] >> 7U));
    }
    out[15] = (uint8)(in[15] << 1U);
    if (carry != 0U) {
        out[15] = (uint8)(out[15] ^ 0x87U);
    }
}

/**
 * @brief  AES-CMAC 计算（RFC 4493），输出完整 16 字节。
 */
static void Crypto_AesCmac(const uint8 key[CRYPTO_AES_KEY_LEN],
                           const uint8 *data, uint32 length,
                           uint8 mac[CRYPTO_AES_CMAC_LEN])
{
    uint8 roundKey[CRYPTO_AES_RK_LEN];
    uint8 zero[CRYPTO_AES_BLOCK_LEN];
    uint8 l[CRYPTO_AES_BLOCK_LEN];
    uint8 k1[CRYPTO_AES_BLOCK_LEN];
    uint8 k2[CRYPTO_AES_BLOCK_LEN];
    uint8 x[CRYPTO_AES_BLOCK_LEN];
    uint8 y[CRYPTO_AES_BLOCK_LEN];
    uint8 block[CRYPTO_AES_BLOCK_LEN];
    uint32 blocks;
    uint32 index;
    uint32 lastOffset;
    uint8 i;
    boolean complete;

    Crypto_AesKeyExpand(key, roundKey);

    Crypto_MemZero(zero, CRYPTO_AES_BLOCK_LEN);
    Crypto_AesEncryptBlock(roundKey, zero, l);
    Crypto_CmacDbl(l, k1);
    Crypto_CmacDbl(k1, k2);

    blocks = (length + (CRYPTO_AES_BLOCK_LEN - 1U)) / CRYPTO_AES_BLOCK_LEN;
    if (blocks == 0U) {
        blocks = 1U;
    }
    complete = ((length != 0U) && ((length % CRYPTO_AES_BLOCK_LEN) == 0U))
                   ? TRUE : FALSE;
    lastOffset = (blocks - 1U) * CRYPTO_AES_BLOCK_LEN;

    Crypto_MemZero(x, CRYPTO_AES_BLOCK_LEN);
    for (index = 0U; (index + 1U) < blocks; ++index) {
        uint32 offset = index * CRYPTO_AES_BLOCK_LEN;

        for (i = 0U; i < 16U; ++i) {
            y[i] = (uint8)(x[i] ^ data[offset + i]);
        }
        Crypto_AesEncryptBlock(roundKey, y, x);
    }

    if (complete == TRUE) {
        for (i = 0U; i < 16U; ++i) {
            block[i] = (uint8)(data[lastOffset + i] ^ k1[i]);
        }
    } else {
        uint32 lastLength = length - lastOffset;

        for (i = 0U; i < 16U; ++i) {
            block[i] = (i < lastLength) ? data[lastOffset + i] : 0U;
        }
        block[lastLength] = (uint8)(block[lastLength] ^ 0x80U);
        for (i = 0U; i < 16U; ++i) {
            block[i] = (uint8)(block[i] ^ k2[i]);
        }
    }

    for (i = 0U; i < 16U; ++i) {
        y[i] = (uint8)(x[i] ^ block[i]);
    }
    Crypto_AesEncryptBlock(roundKey, y, mac);
}

/**
 * @brief  CTR 计数器自增（128 位大端）。
 */
static void Crypto_CtrIncrement(uint8 counter[CRYPTO_AES_BLOCK_LEN])
{
    sint16 i;

    for (i = 15; i >= 0; --i) {
        counter[i] = (uint8)(counter[i] + 1U);
        if (counter[i] != 0U) {
            break;
        }
    }
}

/**
 * @brief  由密钥 ID 构造默认 16 字节计数器初值（前 4 字节大端）。
 */
static void Crypto_BuildDefaultCounter(uint32 keyId,
                                       uint8 counter[CRYPTO_AES_BLOCK_LEN])
{
    Crypto_MemZero(counter, CRYPTO_AES_BLOCK_LEN);
    counter[0] = (uint8)(keyId >> 24U);
    counter[1] = (uint8)(keyId >> 16U);
    counter[2] = (uint8)(keyId >> 8U);
    counter[3] = (uint8)keyId;
}

/**
 * @brief  AES-128 CTR 变换（加解密同构）。
 *
 * 初始计数器块为 keyId（大端）+ 96 位块计数，保证同一密钥下每次调用
 * 使用相同密钥流起点，便于收发两端自洽。
 */
static void Crypto_CtrCrypt(const uint8 key[CRYPTO_AES_KEY_LEN], uint32 keyId,
                            const uint8 *in, uint32 length, uint8 *out)
{
    uint8 roundKey[CRYPTO_AES_RK_LEN];
    uint8 counter[CRYPTO_AES_BLOCK_LEN];
    uint8 stream[CRYPTO_AES_BLOCK_LEN];
    uint32 offset = 0U;
    uint32 i;

    Crypto_AesKeyExpand(key, roundKey);
    Crypto_BuildDefaultCounter(keyId, counter);

    while (offset < length) {
        uint32 chunk = length - offset;

        if (chunk > CRYPTO_AES_BLOCK_LEN) {
            chunk = CRYPTO_AES_BLOCK_LEN;
        }
        Crypto_AesEncryptBlock(roundKey, counter, stream);
        for (i = 0U; i < chunk; ++i) {
            out[offset + i] = (uint8)(in[offset + i] ^ stream[i]);
        }
        offset += chunk;
        Crypto_CtrIncrement(counter);
    }

    Crypto_SecureZero(roundKey, CRYPTO_AES_RK_LEN);
}

/**
 * @brief  AES-128 ECB 变换（长度必须为分组整数倍，支持原地）。
 */
static void Crypto_AesEcbTransform(const uint8 key[CRYPTO_AES_KEY_LEN],
                                   const uint8 *in, uint32 length, uint8 *out,
                                   boolean decrypt)
{
    uint8 roundKey[CRYPTO_AES_RK_LEN];
    uint8 block[CRYPTO_AES_BLOCK_LEN];
    uint8 result[CRYPTO_AES_BLOCK_LEN];
    uint32 offset;

    Crypto_AesKeyExpand(key, roundKey);
    for (offset = 0U; offset < length; offset += CRYPTO_AES_BLOCK_LEN) {
        Crypto_MemCopy(block, &in[offset], CRYPTO_AES_BLOCK_LEN);
        if (decrypt == TRUE) {
            Crypto_AesDecryptBlock(roundKey, block, result);
        } else {
            Crypto_AesEncryptBlock(roundKey, block, result);
        }
        Crypto_MemCopy(&out[offset], result, CRYPTO_AES_BLOCK_LEN);
    }
    Crypto_SecureZero(roundKey, CRYPTO_AES_RK_LEN);
}

/**
 * @brief  AES-128 CBC 变换（显式 IV，长度必须为分组整数倍，支持原地）。
 */
static void Crypto_AesCbcTransform(const uint8 key[CRYPTO_AES_KEY_LEN],
                                   const uint8 iv[CRYPTO_AES_BLOCK_LEN],
                                   const uint8 *in, uint32 length, uint8 *out,
                                   boolean decrypt)
{
    uint8 roundKey[CRYPTO_AES_RK_LEN];
    uint8 previous[CRYPTO_AES_BLOCK_LEN];
    uint8 block[CRYPTO_AES_BLOCK_LEN];
    uint8 result[CRYPTO_AES_BLOCK_LEN];
    uint32 offset;
    uint8 i;

    Crypto_AesKeyExpand(key, roundKey);
    Crypto_MemCopy(previous, iv, CRYPTO_AES_BLOCK_LEN);
    for (offset = 0U; offset < length; offset += CRYPTO_AES_BLOCK_LEN) {
        Crypto_MemCopy(block, &in[offset], CRYPTO_AES_BLOCK_LEN);
        if (decrypt == TRUE) {
            Crypto_AesDecryptBlock(roundKey, block, result);
            for (i = 0U; i < 16U; ++i) {
                result[i] = (uint8)(result[i] ^ previous[i]);
            }
            Crypto_MemCopy(previous, block, CRYPTO_AES_BLOCK_LEN);
        } else {
            for (i = 0U; i < 16U; ++i) {
                block[i] = (uint8)(block[i] ^ previous[i]);
            }
            Crypto_AesEncryptBlock(roundKey, block, result);
            Crypto_MemCopy(previous, result, CRYPTO_AES_BLOCK_LEN);
        }
        Crypto_MemCopy(&out[offset], result, CRYPTO_AES_BLOCK_LEN);
    }
    Crypto_SecureZero(roundKey, CRYPTO_AES_RK_LEN);
    Crypto_SecureZero(previous, CRYPTO_AES_BLOCK_LEN);
}

/**
 * @brief  32 位循环右移。
 */
static uint32 Crypto_Rotr32(uint32 value, uint8 bits)
{
    return (uint32)((value >> bits) | (value << (32U - bits)));
}

/**
 * @brief  SHA-256 压缩函数。
 */
static void Crypto_Sha256Transform(Crypto_Sha256CtxType *ctx,
                                   const uint8 block[CRYPTO_SHA_BLOCK_LEN])
{
    uint32 w[64];
    uint32 a;
    uint32 b;
    uint32 c;
    uint32 d;
    uint32 e;
    uint32 f;
    uint32 g;
    uint32 h;
    uint8 i;

    for (i = 0U; i < 16U; ++i) {
        uint16 base = (uint16)i * 4U;

        w[i] = ((uint32)block[base] << 24U) |
               ((uint32)block[base + 1U] << 16U) |
               ((uint32)block[base + 2U] << 8U) |
               ((uint32)block[base + 3U]);
    }
    for (i = 16U; i < 64U; ++i) {
        uint32 s0 = (uint32)(Crypto_Rotr32(w[i - 15U], 7U) ^
                             Crypto_Rotr32(w[i - 15U], 18U) ^
                             (w[i - 15U] >> 3U));
        uint32 s1 = (uint32)(Crypto_Rotr32(w[i - 2U], 17U) ^
                             Crypto_Rotr32(w[i - 2U], 19U) ^
                             (w[i - 2U] >> 10U));

        w[i] = (uint32)(w[i - 16U] + s0 + w[i - 7U] + s1);
    }

    a = ctx->state[0];
    b = ctx->state[1];
    c = ctx->state[2];
    d = ctx->state[3];
    e = ctx->state[4];
    f = ctx->state[5];
    g = ctx->state[6];
    h = ctx->state[7];

    for (i = 0U; i < 64U; ++i) {
        uint32 s1 = (uint32)(Crypto_Rotr32(e, 6U) ^ Crypto_Rotr32(e, 11U) ^
                             Crypto_Rotr32(e, 25U));
        uint32 ch = (uint32)((e & f) ^ ((uint32)(~e) & g));
        uint32 t1 = (uint32)(h + s1 + ch + Crypto_Sha256K[i] + w[i]);
        uint32 s0 = (uint32)(Crypto_Rotr32(a, 2U) ^ Crypto_Rotr32(a, 13U) ^
                             Crypto_Rotr32(a, 22U));
        uint32 maj = (uint32)((a & b) ^ (a & c) ^ (b & c));
        uint32 t2 = (uint32)(s0 + maj);

        h = g;
        g = f;
        f = e;
        e = (uint32)(d + t1);
        d = c;
        c = b;
        b = a;
        a = (uint32)(t1 + t2);
    }

    ctx->state[0] = (uint32)(ctx->state[0] + a);
    ctx->state[1] = (uint32)(ctx->state[1] + b);
    ctx->state[2] = (uint32)(ctx->state[2] + c);
    ctx->state[3] = (uint32)(ctx->state[3] + d);
    ctx->state[4] = (uint32)(ctx->state[4] + e);
    ctx->state[5] = (uint32)(ctx->state[5] + f);
    ctx->state[6] = (uint32)(ctx->state[6] + g);
    ctx->state[7] = (uint32)(ctx->state[7] + h);
}

/**
 * @brief  SHA-256 初始化。
 */
static void Crypto_Sha256Init(Crypto_Sha256CtxType *ctx)
{
    ctx->state[0] = 0x6A09E667UL;
    ctx->state[1] = 0xBB67AE85UL;
    ctx->state[2] = 0x3C6EF372UL;
    ctx->state[3] = 0xA54FF53AUL;
    ctx->state[4] = 0x510E527FUL;
    ctx->state[5] = 0x9B05688CUL;
    ctx->state[6] = 0x1F83D9ABUL;
    ctx->state[7] = 0x5BE0CD19UL;
    ctx->bufferLength = 0U;
    ctx->totalBits = 0U;
}

/**
 * @brief  SHA-256 数据吸收。
 */
static void Crypto_Sha256Update(Crypto_Sha256CtxType *ctx, const uint8 *data,
                                uint32 length)
{
    uint32 offset = 0U;
    uint32 i;

    ctx->totalBits += ((uint64)length << 3U);

    while (offset < length) {
        uint32 space = CRYPTO_SHA_BLOCK_LEN - ctx->bufferLength;
        uint32 chunk = length - offset;

        if (chunk > space) {
            chunk = space;
        }
        for (i = 0U; i < chunk; ++i) {
            ctx->buffer[ctx->bufferLength + i] = data[offset + i];
        }
        ctx->bufferLength += chunk;
        offset += chunk;

        if (ctx->bufferLength == CRYPTO_SHA_BLOCK_LEN) {
            Crypto_Sha256Transform(ctx, ctx->buffer);
            ctx->bufferLength = 0U;
        }
    }
}

/**
 * @brief  SHA-256 收尾并输出 32 字节摘要。
 */
static void Crypto_Sha256Final(Crypto_Sha256CtxType *ctx,
                               uint8 digest[CRYPTO_SHA256_LEN])
{
    uint64 totalBits = ctx->totalBits;
    uint8 pad = 0x80U;
    uint32 i;

    Crypto_Sha256Update(ctx, &pad, 1U);
    while (ctx->bufferLength != 56U) {
        uint8 zero = 0U;

        Crypto_Sha256Update(ctx, &zero, 1U);
    }
    for (i = 0U; i < 8U; ++i) {
        ctx->buffer[56U + i] = (uint8)(totalBits >> (56U - (8U * i)));
    }
    Crypto_Sha256Transform(ctx, ctx->buffer);
    ctx->bufferLength = 0U;

    for (i = 0U; i < 8U; ++i) {
        digest[(i * 4U) + 0U] = (uint8)(ctx->state[i] >> 24U);
        digest[(i * 4U) + 1U] = (uint8)(ctx->state[i] >> 16U);
        digest[(i * 4U) + 2U] = (uint8)(ctx->state[i] >> 8U);
        digest[(i * 4U) + 3U] = (uint8)ctx->state[i];
    }
}

/**
 * @brief  SHA-256 一次性摘要（内部辅助）。
 */
static void Crypto_Sha256Hash(const uint8 *data, uint32 length,
                              uint8 digest[CRYPTO_SHA256_LEN])
{
    Crypto_Sha256CtxType ctx;

    Crypto_Sha256Init(&ctx);
    Crypto_Sha256Update(&ctx, data, length);
    Crypto_Sha256Final(&ctx, digest);
}

/**
 * @brief  HMAC-SHA256 原始计算（keyLen 可为任意长度）。
 */
static void Crypto_HmacSha256Raw(const uint8 *key, uint32 keyLen,
                                 const uint8 *data, uint32 length,
                                 uint8 mac[CRYPTO_HMAC_SHA256_LEN])
{
    uint8 keyBlock[CRYPTO_SHA_BLOCK_LEN];
    uint8 innerPad[CRYPTO_SHA_BLOCK_LEN];
    uint8 outerPad[CRYPTO_SHA_BLOCK_LEN];
    uint8 innerHash[CRYPTO_SHA256_LEN];
    uint8 keyHash[CRYPTO_SHA256_LEN];
    Crypto_Sha256CtxType ctx;
    uint32 i;
    const uint8 *effectiveKey = key;
    uint32 effectiveLen = keyLen;

    Crypto_MemZero(keyBlock, CRYPTO_SHA_BLOCK_LEN);
    if (keyLen > CRYPTO_SHA_BLOCK_LEN) {
        Crypto_Sha256Hash(key, keyLen, keyHash);
        effectiveKey = keyHash;
        effectiveLen = CRYPTO_SHA256_LEN;
    }
    for (i = 0U; i < effectiveLen; ++i) {
        keyBlock[i] = effectiveKey[i];
    }
    for (i = 0U; i < CRYPTO_SHA_BLOCK_LEN; ++i) {
        innerPad[i] = (uint8)(keyBlock[i] ^ 0x36U);
        outerPad[i] = (uint8)(keyBlock[i] ^ 0x5CU);
    }

    Crypto_Sha256Init(&ctx);
    Crypto_Sha256Update(&ctx, innerPad, CRYPTO_SHA_BLOCK_LEN);
    Crypto_Sha256Update(&ctx, data, length);
    Crypto_Sha256Final(&ctx, innerHash);

    Crypto_Sha256Init(&ctx);
    Crypto_Sha256Update(&ctx, outerPad, CRYPTO_SHA_BLOCK_LEN);
    Crypto_Sha256Update(&ctx, innerHash, CRYPTO_SHA256_LEN);
    Crypto_Sha256Final(&ctx, mac);

    Crypto_SecureZero(keyBlock, CRYPTO_SHA_BLOCK_LEN);
    Crypto_SecureZero(innerPad, CRYPTO_SHA_BLOCK_LEN);
    Crypto_SecureZero(outerPad, CRYPTO_SHA_BLOCK_LEN);
    Crypto_SecureZero(innerHash, CRYPTO_SHA256_LEN);
    Crypto_SecureZero(keyHash, CRYPTO_SHA256_LEN);
}

/**
 * @brief  CRC-32/ISO-HDLC 单字节更新（反射多项式 0xEDB88320）。
 */
static uint32 Crypto_Crc32Update(uint32 crc, uint8 byte)
{
    uint8 bit;

    crc = (uint32)(crc ^ (uint32)byte);
    for (bit = 0U; bit < 8U; ++bit) {
        if ((crc & 0x01UL) != 0UL) {
            crc = (uint32)((crc >> 1U) ^ 0xEDB88320UL);
        } else {
            crc = (uint32)(crc >> 1U);
        }
    }
    return crc;
}

/**
 * @brief  xorshift64* 下一步。
 */
static uint64 Crypto_RngNext(void)
{
    uint64 x = Crypto_RngState;

    x = (uint64)(x ^ (x >> 12U));
    x = (uint64)(x ^ (x << 25U));
    x = (uint64)(x ^ (x >> 27U));
    Crypto_RngState = x;
    return (uint64)(x * 2685821657736338717ULL);
}

/**
 * @brief  常数时间比较，避免时序侧信道。
 */
static boolean Crypto_ConstantTimeEqual(const uint8 *left, const uint8 *right,
                                        uint32 length)
{
    uint8 diff = 0U;
    uint32 i;

    for (i = 0U; i < length; ++i) {
        diff = (uint8)(diff | (uint8)(left[i] ^ right[i]));
    }
    return (diff == 0U) ? TRUE : FALSE;
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void Crypto_Init(void)
{
    uint16 i;

    for (i = 0U; i < 256U; ++i) {
        Crypto_InvSbox[Crypto_Sbox[i]] = (uint8)i;
    }
    Crypto_RngState = 0x9E3779B97F4A7C15ULL;
    Crypto_Initialized = TRUE;
}

/**
 * @brief  解析 MAC 算法标识（ANY -> CMAC）。
 */
static boolean Crypto_ResolveMacAlg(uint8 algId, uint8 *resolved)
{
    if (algId == CRYPTO_ALG_ANY) {
        *resolved = CRYPTO_ALG_AES_CMAC_128;
        return TRUE;
    }
    if ((algId == CRYPTO_ALG_AES_CMAC_128) ||
        (algId == CRYPTO_ALG_HMAC_SHA256)) {
        *resolved = algId;
        return TRUE;
    }
    return FALSE;
}

/**
 * @brief  解析对称算法标识（ANY -> CTR）。
 */
static boolean Crypto_ResolveCipherAlg(uint8 algId, uint8 *resolved)
{
    if (algId == CRYPTO_ALG_ANY) {
        *resolved = CRYPTO_ALG_AES_128_CTR;
        return TRUE;
    }
    if ((algId == CRYPTO_ALG_AES_128_CTR) ||
        (algId == CRYPTO_ALG_AES_128_ECB) ||
        (algId == CRYPTO_ALG_AES_128_CBC)) {
        *resolved = algId;
        return TRUE;
    }
    return FALSE;
}

void Crypto_Aes128EncryptBlockRaw(const uint8 *key, const uint8 *in,
                                  uint8 *out)
{
    uint8 roundKey[CRYPTO_AES_RK_LEN];

    if ((key == NULL_PTR) || (in == NULL_PTR) || (out == NULL_PTR)) {
        return;
    }
    Crypto_AesKeyExpand(key, roundKey);
    Crypto_AesEncryptBlock(roundKey, in, out);
    Crypto_SecureZero(roundKey, CRYPTO_AES_RK_LEN);
}

void Crypto_Aes128DecryptBlockRaw(const uint8 *key, const uint8 *in,
                                  uint8 *out)
{
    uint8 roundKey[CRYPTO_AES_RK_LEN];

    if ((key == NULL_PTR) || (in == NULL_PTR) || (out == NULL_PTR)) {
        return;
    }
    Crypto_AesKeyExpand(key, roundKey);
    Crypto_AesDecryptBlock(roundKey, in, out);
    Crypto_SecureZero(roundKey, CRYPTO_AES_RK_LEN);
}

void Crypto_Aes128CmacRaw(const uint8 *key, const uint8 *data, uint32 length,
                          uint8 *mac)
{
    if ((key == NULL_PTR) || (mac == NULL_PTR) ||
        ((data == NULL_PTR) && (length != 0U))) {
        return;
    }
    Crypto_AesCmac(key, data, length, mac);
}

Std_ReturnType Crypto_MacGenerateAlg(uint32 keyId, uint8 algId,
                                     const uint8 *data, uint32 length,
                                     uint8 *mac, uint32 *macLength)
{
    uint8 key[CRYPTO_AES_KEY_LEN];
    uint8 fullMac[CRYPTO_HMAC_SHA256_LEN];
    uint8 resolved = 0U;
    uint32 fullLen;
    uint32 i;

    if ((mac == NULL_PTR) || (macLength == NULL_PTR) ||
        ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_MAC_GENERATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Crypto_ResolveMacAlg(algId, &resolved) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_MAC_GENERATE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    if (Crypto_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_MAC_GENERATE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    fullLen = (resolved == CRYPTO_ALG_HMAC_SHA256)
                  ? CRYPTO_HMAC_SHA256_LEN : CRYPTO_AES_CMAC_LEN;
    if (*macLength < fullLen) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_MAC_GENERATE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    Crypto_LoadKey(keyId, key);
    if (resolved == CRYPTO_ALG_HMAC_SHA256) {
        Crypto_HmacSha256Raw(key, CRYPTO_AES_KEY_LEN, data, length,
                             fullMac);
    } else {
        Crypto_AesCmac(key, data, length, fullMac);
    }
    for (i = 0U; i < fullLen; ++i) {
        mac[i] = fullMac[i];
    }
    *macLength = fullLen;
    Crypto_SecureZero(key, CRYPTO_AES_KEY_LEN);
    Crypto_SecureZero(fullMac, CRYPTO_HMAC_SHA256_LEN);
    return E_OK;
}

Std_ReturnType Crypto_MacGenerate(uint32 keyId, const uint8 *data, uint32 length,
                                  uint8 *mac, uint32 *macLength)
{
    return Crypto_MacGenerateAlg(keyId, CRYPTO_ALG_AES_CMAC_128, data,
                                 length, mac, macLength);
}

Std_ReturnType Crypto_MacVerifyAlg(uint32 keyId, uint8 algId,
                                   const uint8 *data, uint32 length,
                                   const uint8 *mac, uint32 macLength)
{
    uint8 key[CRYPTO_AES_KEY_LEN];
    uint8 fullMac[CRYPTO_HMAC_SHA256_LEN];
    uint8 resolved = 0U;
    uint32 fullLen;
    boolean match;

    if ((mac == NULL_PTR) || ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_MAC_VERIFY,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Crypto_ResolveMacAlg(algId, &resolved) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_MAC_VERIFY,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    if (Crypto_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_MAC_VERIFY,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    fullLen = (resolved == CRYPTO_ALG_HMAC_SHA256)
                  ? CRYPTO_HMAC_SHA256_LEN : CRYPTO_AES_CMAC_LEN;
    if ((macLength == 0U) || (macLength > fullLen)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_MAC_VERIFY,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    Crypto_LoadKey(keyId, key);
    if (resolved == CRYPTO_ALG_HMAC_SHA256) {
        Crypto_HmacSha256Raw(key, CRYPTO_AES_KEY_LEN, data, length,
                             fullMac);
    } else {
        Crypto_AesCmac(key, data, length, fullMac);
    }

    match = Crypto_ConstantTimeEqual(fullMac, mac, macLength);
    Crypto_SecureZero(key, CRYPTO_AES_KEY_LEN);
    Crypto_SecureZero(fullMac, CRYPTO_HMAC_SHA256_LEN);
    return (match == TRUE) ? E_OK : E_NOT_OK;
}

Std_ReturnType Crypto_MacVerify(uint32 keyId, const uint8 *data, uint32 length,
                                const uint8 *mac, uint32 macLength)
{
    return Crypto_MacVerifyAlg(keyId, CRYPTO_ALG_AES_CMAC_128, data, length,
                               mac, macLength);
}

Std_ReturnType Crypto_HmacSha256(uint32 keyId, const uint8 *data, uint32 length,
                                 uint8 *mac, uint32 *macLength)
{
    if ((mac == NULL_PTR) || (macLength == NULL_PTR) ||
        ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_HMAC_SHA256,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (*macLength < CRYPTO_HMAC_SHA256_LEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_HMAC_SHA256,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    return Crypto_MacGenerateAlg(keyId, CRYPTO_ALG_HMAC_SHA256, data, length,
                                 mac, macLength);
}

Std_ReturnType Crypto_EncryptAlg(uint32 keyId, uint8 algId,
                                 const uint8 *plain, uint32 length,
                                 uint8 *cipher)
{
    uint8 key[CRYPTO_AES_KEY_LEN];
    uint8 iv[CRYPTO_AES_BLOCK_LEN];
    uint8 resolved = 0U;

    if ((plain == NULL_PTR) || (cipher == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_ENCRYPT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Crypto_ResolveCipherAlg(algId, &resolved) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_ENCRYPT,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    if (Crypto_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_ENCRYPT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (((resolved == CRYPTO_ALG_AES_128_ECB) ||
         (resolved == CRYPTO_ALG_AES_128_CBC)) &&
        ((length % CRYPTO_AES_BLOCK_LEN) != 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_ENCRYPT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    Crypto_LoadKey(keyId, key);
    if (resolved == CRYPTO_ALG_AES_128_ECB) {
        Crypto_AesEcbTransform(key, plain, length, cipher, FALSE);
    } else if (resolved == CRYPTO_ALG_AES_128_CBC) {
        Crypto_BuildDefaultCounter(keyId, iv);
        Crypto_AesCbcTransform(key, iv, plain, length, cipher, FALSE);
    } else {
        Crypto_CtrCrypt(key, keyId, plain, length, cipher);
    }
    Crypto_SecureZero(key, CRYPTO_AES_KEY_LEN);
    return E_OK;
}

Std_ReturnType Crypto_DecryptAlg(uint32 keyId, uint8 algId,
                                 const uint8 *cipher, uint32 length,
                                 uint8 *plain)
{
    uint8 key[CRYPTO_AES_KEY_LEN];
    uint8 iv[CRYPTO_AES_BLOCK_LEN];
    uint8 resolved = 0U;

    if ((cipher == NULL_PTR) || (plain == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_DECRYPT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Crypto_ResolveCipherAlg(algId, &resolved) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_DECRYPT,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    if (Crypto_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_DECRYPT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (((resolved == CRYPTO_ALG_AES_128_ECB) ||
         (resolved == CRYPTO_ALG_AES_128_CBC)) &&
        ((length % CRYPTO_AES_BLOCK_LEN) != 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_DECRYPT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    Crypto_LoadKey(keyId, key);
    if (resolved == CRYPTO_ALG_AES_128_ECB) {
        Crypto_AesEcbTransform(key, cipher, length, plain, TRUE);
    } else if (resolved == CRYPTO_ALG_AES_128_CBC) {
        Crypto_BuildDefaultCounter(keyId, iv);
        Crypto_AesCbcTransform(key, iv, cipher, length, plain, TRUE);
    } else {
        Crypto_CtrCrypt(key, keyId, cipher, length, plain);
    }
    Crypto_SecureZero(key, CRYPTO_AES_KEY_LEN);
    return E_OK;
}

Std_ReturnType Crypto_Encrypt(uint32 keyId, const uint8 *plain, uint32 length,
                              uint8 *cipher)
{
    return Crypto_EncryptAlg(keyId, CRYPTO_ALG_AES_128_CTR, plain, length,
                             cipher);
}

Std_ReturnType Crypto_Decrypt(uint32 keyId, const uint8 *cipher, uint32 length,
                              uint8 *plain)
{
    return Crypto_DecryptAlg(keyId, CRYPTO_ALG_AES_128_CTR, cipher, length,
                             plain);
}

Std_ReturnType Crypto_AesEcbEncrypt(uint32 keyId, const uint8 *plain,
                                    uint32 length, uint8 *cipher)
{
    if ((plain == NULL_PTR) || (cipher == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_AES_ECB,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    return Crypto_EncryptAlg(keyId, CRYPTO_ALG_AES_128_ECB, plain, length,
                             cipher);
}

Std_ReturnType Crypto_AesEcbDecrypt(uint32 keyId, const uint8 *cipher,
                                    uint32 length, uint8 *plain)
{
    if ((cipher == NULL_PTR) || (plain == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_AES_ECB,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    return Crypto_DecryptAlg(keyId, CRYPTO_ALG_AES_128_ECB, cipher, length,
                             plain);
}

Std_ReturnType Crypto_AesCbcEncrypt(uint32 keyId, const uint8 *iv,
                                    const uint8 *plain, uint32 length,
                                    uint8 *cipher)
{
    uint8 key[CRYPTO_AES_KEY_LEN];

    if ((iv == NULL_PTR) || (plain == NULL_PTR) || (cipher == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_AES_CBC,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Crypto_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_AES_CBC,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((length % CRYPTO_AES_BLOCK_LEN) != 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_AES_CBC,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    Crypto_LoadKey(keyId, key);
    Crypto_AesCbcTransform(key, iv, plain, length, cipher, FALSE);
    Crypto_SecureZero(key, CRYPTO_AES_KEY_LEN);
    return E_OK;
}

Std_ReturnType Crypto_AesCbcDecrypt(uint32 keyId, const uint8 *iv,
                                    const uint8 *cipher, uint32 length,
                                    uint8 *plain)
{
    uint8 key[CRYPTO_AES_KEY_LEN];

    if ((iv == NULL_PTR) || (cipher == NULL_PTR) || (plain == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_AES_CBC,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Crypto_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_AES_CBC,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((length % CRYPTO_AES_BLOCK_LEN) != 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_AES_CBC,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    Crypto_LoadKey(keyId, key);
    Crypto_AesCbcTransform(key, iv, cipher, length, plain, TRUE);
    Crypto_SecureZero(key, CRYPTO_AES_KEY_LEN);
    return E_OK;
}

Std_ReturnType Crypto_Hash(const uint8 *data, uint32 length, uint8 *digest,
                           uint32 *digestLength)
{
    Crypto_Sha256CtxType ctx;

    if ((digest == NULL_PTR) || (digestLength == NULL_PTR) ||
        ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_HASH,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (*digestLength < CRYPTO_SHA256_LEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_HASH,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Crypto_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_HASH,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    Crypto_Sha256Init(&ctx);
    Crypto_Sha256Update(&ctx, data, length);
    Crypto_Sha256Final(&ctx, digest);
    *digestLength = CRYPTO_SHA256_LEN;
    return E_OK;
}

Std_ReturnType Crypto_Crc32(const uint8 *data, uint32 length, uint32 *crc)
{
    uint32 value = 0xFFFFFFFFUL;
    uint32 i;

    if ((crc == NULL_PTR) || ((data == NULL_PTR) && (length != 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_CRC32,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Crypto_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_CRC32,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        value = Crypto_Crc32Update(value, data[i]);
    }
    *crc = (uint32)(value ^ 0xFFFFFFFFUL);
    return E_OK;
}

Std_ReturnType Crypto_RandomGenerate(uint8 *buf, uint32 length)
{
    uint32 offset = 0U;

    if (buf == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_RANDOM_GENERATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Crypto_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_RANDOM_GENERATE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Crypto_Hal_GetEntropy(buf, length) == TRUE) {
        return E_OK;
    }
    while (offset < length) {
        uint64 value = Crypto_RngNext();
        uint8 byteIdx;

        for (byteIdx = 0U; (byteIdx < 8U) && (offset < length); ++byteIdx) {
            buf[offset] = (uint8)(value >> (8U * byteIdx));
            ++offset;
        }
    }
    return E_OK;
}

void Crypto_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CRYPTO, CRYPTO_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }

    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CRYPTO;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
