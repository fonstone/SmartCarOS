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
/** @brief 读取版本信息。 */
void ComXf_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* COMXF_H */
