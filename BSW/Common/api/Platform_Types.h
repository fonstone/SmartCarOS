/**
 * @file    Platform_Types.h
 * @brief   SmartCarOs 平台类型（AUTOSAR Platform Types 子集）。
 *
 * 所有 BSW 模块统一使用本文件的定长类型，禁止直接依赖编译器内建类型。
 */

#ifndef PLATFORM_TYPES_H
#define PLATFORM_TYPES_H

#include <stdint.h>
#include <stddef.h>

/** @brief 布尔类型。 */
typedef uint8_t boolean;

#ifndef TRUE
#define TRUE    ((boolean)1U)
#endif
#ifndef FALSE
#define FALSE   ((boolean)0U)
#endif

typedef uint8_t     uint8;
typedef uint16_t    uint16;
typedef uint32_t    uint32;
typedef uint64_t    uint64;
typedef int8_t      sint8;
typedef int16_t     sint16;
typedef int32_t     sint32;
typedef int64_t     sint64;

typedef uint8_t     uint8_least;
typedef uint16_t    uint16_least;
typedef uint32_t    uint32_least;
typedef int8_t      sint8_least;
typedef int16_t     sint16_least;
typedef int32_t     sint32_least;

typedef float       float32;
typedef double      float64;

/** @brief 字节序标识。 */
#define CPU_TYPE_8      8U
#define CPU_TYPE_16     16U
#define CPU_TYPE_32     32U
#define CPU_TYPE_64     64U

#if defined(__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 8)
#define CPU_TYPE        CPU_TYPE_64
#elif defined(__SIZEOF_POINTER__) && (__SIZEOF_POINTER__ == 4)
#define CPU_TYPE        CPU_TYPE_32
#else
#define CPU_TYPE        CPU_TYPE_32
#endif

#if defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#define CPU_BYTE_ORDER  HIGH_BYTE_FIRST
#else
#define CPU_BYTE_ORDER  LOW_BYTE_FIRST
#endif

#define HIGH_BYTE_FIRST 0
#define LOW_BYTE_FIRST  1

#endif /* PLATFORM_TYPES_H */
