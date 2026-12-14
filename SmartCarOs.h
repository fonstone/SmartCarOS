/**
 * @file    SmartCarOs.h
 * @brief   SmartCarOs 产品标识与版本。
 *
 * 该头文件是工程唯一的产品身份入口：构建系统、诊断、DFX 与文档
 * 统一从这里读取版本信息。
 */

#ifndef SMARTCAROS_H
#define SMARTCAROS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 产品名称。 */
#define SMARTCAROS_PRODUCT_NAME         "SmartCarOs"
/** @brief 产品版本。 */
#define SMARTCAROS_VERSION_MAJOR        (3U)
#define SMARTCAROS_VERSION_MINOR        (0U)
#define SMARTCAROS_VERSION_PATCH        (0U)
/** @brief 版本字符串。 */
#define SMARTCAROS_VERSION_STRING       "3.0.0"
/** @brief 厂商 ID（'SC'）。 */
#define SMARTCAROS_VENDOR_ID_VALUE      (0x5343U)
/** @brief AUTOSAR OS 兼容基数。 */
#define SMARTCAROS_AUTOSAR_RELEASE      "R21-11"
/** @brief API 前缀约定。 */
#define SMARTCAROS_OS_PREFIX            "osEE_"
#define SMARTCAROS_BSW_PREFIX           "<Module>_"

/**
 * @brief  返回完整版本字符串，例如 "SmartCarOs 3.0.0"。
 */
static inline const char *SmartCarOs_GetVersionString(void)
{
    return SMARTCAROS_PRODUCT_NAME " " SMARTCAROS_VERSION_STRING;
}

/**
 * @brief  判断版本是否兼容（主版本一致）。
 */
static inline int SmartCarOs_IsCompatible(uint32_t major)
{
    return (major == SMARTCAROS_VERSION_MAJOR) ? 1 : 0;
}

#ifdef __cplusplus
}
#endif

#endif /* SMARTCAROS_H */
