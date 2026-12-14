/**
 * @file    test_framework.h
 * @brief   SmartCarOs 主机测试极简框架。
 */

#ifndef TEST_FRAMEWORK_H
#define TEST_FRAMEWORK_H

#include <stdio.h>

extern int Test_Total;
extern int Test_Failed;

#define TEST_BEGIN(name)                                                       \
    do {                                                                       \
        ++Test_Total;                                                          \
        printf("[ RUN      ] %s\n", (name));                                   \
    } while (0)

#define TEST_ASSERT(cond)                                                      \
    do {                                                                       \
        if (!(cond)) {                                                         \
            ++Test_Failed;                                                     \
            printf("[  FAILED  ] %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
        }                                                                      \
    } while (0)

#define TEST_ASSERT_EQ(expected, actual)                                       \
    do {                                                                       \
        long long e_ = (long long)(expected);                                  \
        long long a_ = (long long)(actual);                                    \
        if (e_ != a_) {                                                        \
            ++Test_Failed;                                                     \
            printf("[  FAILED  ] %s:%d: expected %lld, got %lld\n",            \
                   __FILE__, __LINE__, e_, a_);                                \
        }                                                                      \
    } while (0)

#define TEST_ASSERT_MEM(expected, actual, length)                              \
    do {                                                                       \
        size_t i_;                                                             \
        const unsigned char *e_ = (const unsigned char *)(expected);           \
        const unsigned char *a_ = (const unsigned char *)(actual);             \
        for (i_ = 0U; i_ < (size_t)(length); ++i_) {                           \
            if (e_[i_] != a_[i_]) {                                            \
                ++Test_Failed;                                                 \
                printf("[  FAILED  ] %s:%d: mem mismatch at %u\n",             \
                       __FILE__, __LINE__, (unsigned)i_);                      \
                break;                                                         \
            }                                                                  \
        }                                                                      \
    } while (0)

#endif /* TEST_FRAMEWORK_H */
