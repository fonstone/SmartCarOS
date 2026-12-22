/**
 * @file    Std_Types.h
 * @brief   SmartCarOs 标准类型（AUTOSAR Std_Types 子集）。
 *
 * 注意：本文件不定义 StatusType，OS 内核的 StatusType/E_OS_* 由
 * ee_api_types.h 提供；BSW 公开 API 统一返回 Std_ReturnType。
 */

#ifndef STD_TYPES_H
#define STD_TYPES_H

#include "Platform_Types.h"
#include "Compiler.h"

/** @brief 空指针。 */
#ifndef NULL_PTR
#define NULL_PTR ((void *)0)
#endif

/** @brief AUTOSAR 标准返回类型。 */
#ifndef OSEE_STD_RETURN_TYPE_DEFINED
#define OSEE_STD_RETURN_TYPE_DEFINED
typedef uint8 Std_ReturnType;
#endif

#ifndef E_OK
#define E_OK        ((Std_ReturnType)0U)
#endif
#ifndef E_NOT_OK
#define E_NOT_OK    ((Std_ReturnType)1U)
#endif
#ifndef E_BUSY
#define E_BUSY      ((Std_ReturnType)2U)
#endif
#ifndef E_TIMEOUT
#define E_TIMEOUT   ((Std_ReturnType)3U)
#endif

#ifndef SET_BIT
#define SET_BIT(reg, bit)       ((reg) |= (uint32)(1UL << (bit)))
#endif
#ifndef CLR_BIT
#define CLR_BIT(reg, bit)       ((reg) &= ~(uint32)(1UL << (bit)))
#endif
#ifndef GET_BIT
#define GET_BIT(reg, bit)       ((((reg) >> (bit)) & 1UL) != 0UL)
#endif
#ifndef BIT_MASK
#define BIT_MASK(width)         ((width) >= 32U ? 0xFFFFFFFFUL : \
                                 ((1UL << (width)) - 1UL))
#endif

/** @brief 模块版本信息。 */
typedef struct Std_VersionInfoType_tag {
    uint16 vendorID;
    uint16 moduleID;
    uint8  sw_major_version;
    uint8  sw_minor_version;
    uint8  sw_patch_version;
} Std_VersionInfoType;

/** @brief 开关类型。 */
typedef uint8 Std_OnOffType;
#define STD_ON      (1U)
#define STD_OFF     (0U)

/** @brief 高低电平。 */
typedef uint8 Std_LevelType;
#define STD_HIGH    ((Std_LevelType)1U)
#define STD_LOW     ((Std_LevelType)0U)

/** @brief 主动/被动。 */
typedef uint8 Std_ActiveType;
#define STD_ACTIVE  ((Std_ActiveType)1U)
#define STD_IDLE    ((Std_ActiveType)0U)

/** @brief 通用枚举结果。 */
typedef uint8 Std_TransformerErrorCode;

#endif /* STD_TYPES_H */
