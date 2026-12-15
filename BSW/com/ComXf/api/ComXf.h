/**
 * @file    ComXf.h
 * @brief   SmartCarOs 信号序列化/转换（COM Transformer）。
 */

#ifndef COMXF_H
#define COMXF_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 转换器 ID。 */
typedef uint16 ComXf_TransformerIdType;

/** @brief 序列化头（ID + 计数器 + CRC16）。 */
typedef struct ComXf_HeaderType_tag {
    uint16 transformerId;
    uint8  counter;
    uint16 crc;
} ComXf_HeaderType;

/** @brief 线性转换配置：physical = (raw * scale / 2^shift) + offset。 */
typedef struct ComXf_LinearConfigType_tag {
    sint32 scale;
    sint32 offset;
    uint8  shift;
} ComXf_LinearConfigType;

/** @brief 枚举映射表项。 */
typedef struct ComXf_EnumMapEntryType_tag {
    uint16 from;
    uint16 to;
} ComXf_EnumMapEntryType;

#define COMXF_HEADER_SIZE   ((uint16)5U)
#define COMXF_MAX_PAYLOAD   ((uint16)64U)

/** @brief 初始化。 */
Std_ReturnType ComXf_Init(void);
/** @brief 反初始化。 */
void ComXf_DeInit(void);

/** @brief 应用数据 → PDU（加头 + CRC）。 */
Std_ReturnType ComXf_Serialize(ComXf_TransformerIdType transformerId,
                               const void *appData, uint16 appLength,
                               uint8 *pduData, uint16 *pduLength);
/** @brief PDU → 应用数据（校验 CRC）。 */
Std_ReturnType ComXf_Deserialize(const uint8 *pduData, uint16 pduLength,
                                 void *appData, uint16 appCapacity,
                                 uint16 *appLength);
/** @brief 读取当前计数器。 */
uint8 ComXf_GetCounter(void);
/** @brief CRC16-CCITT。 */
uint16 ComXf_Crc16(const uint8 *data, uint16 length);
/** @brief 原始值 → 物理值线性转换。 */
Std_ReturnType ComXf_RawToPhysical(sint32 raw, const ComXf_LinearConfigType *config,
                                   sint32 *physical);
/** @brief 物理值 → 原始值线性逆转换。 */
Std_ReturnType ComXf_PhysicalToRaw(sint32 physical,
                                   const ComXf_LinearConfigType *config,
                                   sint32 *raw);
/** @brief 枚举值映射。 */
Std_ReturnType ComXf_MapEnum(uint16 value, const ComXf_EnumMapEntryType *map,
                             uint8 count, uint16 *mapped);
/** @brief 读取版本信息。 */
void ComXf_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* COMXF_H */
