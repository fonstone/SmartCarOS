/**
 * @file    Bsw_Vin.h
 * @brief   BSW 共享车辆识别码（VIN）数据源。
 *
 * Dcm F190 读写与 DoIP 车辆公告统一读取该数据源，避免两处 VIN 不一致。
 */

#ifndef BSW_VIN_H
#define BSW_VIN_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief VIN 长度（字节）。 */
#define BSW_VIN_LENGTH              ((uint8)17U)

/** @brief 恢复出厂默认 VIN（SMARTCAROSVIN0001）。 */
void BswVin_ResetDefault(void);

/**
 * @brief  写入 VIN。
 * @return E_OK 表示已更新。
 */
Std_ReturnType BswVin_Set(const uint8 *Vin);

/**
 * @brief  读取当前 VIN（17 字节）。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType BswVin_Get(uint8 *Vin);

#ifdef __cplusplus
}
#endif

#endif /* BSW_VIN_H */
