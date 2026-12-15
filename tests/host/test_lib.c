/**
 * @file    test_lib.c
 * @brief   LIB（libc/BMC/MemMap）主机单元测试。
 */

#include "test_framework.h"

#include "qn_libcutil.h"
#include "Bmc.h"

/**
 * @brief  测试 qn_memcpy 的短拷贝、对齐与尾部。
 */
static void test_memcpy(void)
{
    unsigned char src[64];
    unsigned char dst[64];
    unsigned int i;

    TEST_BEGIN("qn_memcpy basic/aligned/tail");

    for (i = 0U; i < sizeof(src); ++i) {
        src[i] = (unsigned char)(i * 3U + 1U);
        dst[i] = 0U;
    }

    TEST_ASSERT(qn_memcpy(dst, src, 4U) == dst);
    TEST_ASSERT_MEM(src, dst, 4U);

    TEST_ASSERT(qn_memcpy(&dst[1], &src[1], 32U) == &dst[1]);
    TEST_ASSERT_MEM(&src[1], &dst[1], 32U);

    TEST_ASSERT(qn_memcpy(&dst[3], &src[5], 21U) == &dst[3]);
    TEST_ASSERT_MEM(&src[5], &dst[3], 21U);
}

/**
 * @brief  测试 qn_memset 的字节扩展与对齐填充。
 */
static void test_memset(void)
{
    unsigned char buf[48];
    unsigned int i;

    TEST_BEGIN("qn_memset alignment/pattern");

    for (i = 0U; i < sizeof(buf); ++i) {
        buf[i] = 0U;
    }

    TEST_ASSERT(qn_memset(buf, 0x5A, sizeof(buf)) == buf);
    for (i = 0U; i < sizeof(buf); ++i) {
        TEST_ASSERT_EQ(0x5A, buf[i]);
    }

    TEST_ASSERT(qn_memset(&buf[1], 0xA5, 17U) == &buf[1]);
    TEST_ASSERT_EQ(0xA5, buf[1]);
    TEST_ASSERT_EQ(0xA5, buf[17]);
    TEST_ASSERT_EQ(0x5A, buf[18]);
}

/**
 * @brief  测试字符串函数。
 */
static void test_string(void)
{
    char buf[16];

    TEST_BEGIN("qn_string functions");

    TEST_ASSERT_EQ(5, qn_strlen("hello"));
    TEST_ASSERT_EQ(0, qn_strlen(NULL));
    TEST_ASSERT_EQ(3, qn_strnlen("hello", 3));
    TEST_ASSERT_EQ(0, qn_strnlen(NULL, 10));

    TEST_ASSERT(qn_strcpy(buf, "abc") == buf);
    TEST_ASSERT_EQ(0, qn_strcmp(buf, "abc"));
    TEST_ASSERT(qn_strcmp("abd", "abc") > 0);
    TEST_ASSERT(qn_strcmp("abc", "abd") < 0);
    TEST_ASSERT_EQ(0, qn_strncmp("abcdef", "abcxyz", 3));

    qn_strncpy(buf, "xy", 4);
    TEST_ASSERT_EQ('x', buf[0]);
    TEST_ASSERT_EQ('y', buf[1]);
}

/**
 * @brief  测试 qn_rand 可重复性。
 */
static void test_rand(void)
{
    int a;
    int b;

    TEST_BEGIN("qn_rand deterministic");

    qn_srand(12345UL);
    a = qn_rand();
    qn_srand(12345UL);
    b = qn_rand();
    TEST_ASSERT_EQ(a, b);
    TEST_ASSERT(a != qn_rand());
}

/**
 * @brief  测试 BMC 原子原语。
 */
static void test_bmc(void)
{
    volatile uint32_t value = 10U;
    volatile uint32_t flag = 0U;
    Bmc_VersionInfoType version;

    TEST_BEGIN("BMC atomics");

    TEST_ASSERT_EQ(10, Bmc_Exchange_32(&value, 20U));
    TEST_ASSERT_EQ(20, value);

    TEST_ASSERT_EQ(BMC_TRUE, Bmc_CompareExchange_32(&value, 20U, 30U));
    TEST_ASSERT_EQ(30, value);
    TEST_ASSERT_EQ(BMC_FALSE, Bmc_CompareExchange_32(&value, 20U, 40U));
    TEST_ASSERT_EQ(30, value);

    TEST_ASSERT_EQ(30, Bmc_FetchAdd_32(&value, 5U));
    TEST_ASSERT_EQ(35, value);

    TEST_ASSERT_EQ(35, Bmc_FetchSub_32(&value, 5U));
    TEST_ASSERT_EQ(30, value);

    TEST_ASSERT_EQ(30, Bmc_FetchOr_32(&value, 0x01U));
    TEST_ASSERT_EQ(31, value);
    TEST_ASSERT_EQ(31, Bmc_FetchAnd_32(&value, 0xFEU));
    TEST_ASSERT_EQ(30, value);
    TEST_ASSERT_EQ(30, Bmc_FetchXor_32(&value, 0x0FU));
    TEST_ASSERT_EQ(17, value);

    TEST_ASSERT_EQ(BMC_FALSE, Bmc_FlagTestAndSet(&flag, 0x1U));
    TEST_ASSERT_EQ(BMC_TRUE, Bmc_FlagTestAndSet(&flag, 0x1U));
    Bmc_FlagClear(&flag, 0x1U);
    TEST_ASSERT_EQ(0, flag);

    Bmc_GetVersionInfo(&version);
    TEST_ASSERT_EQ(0x5343, version.vendorID);
    TEST_ASSERT_EQ(1, version.moduleID);
}

/**
 * @brief  LIB 测试入口。
 */
void run_lib_tests(void)
{
    test_memcpy();
    test_memset();
    test_string();
    test_rand();
    test_bmc();
}
