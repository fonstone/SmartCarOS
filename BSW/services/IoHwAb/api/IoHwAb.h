/**
 * @file    IoHwAb.h
 * @brief   SmartCarOs I/O 硬件抽象（信号级）。
 */

#ifndef IOHWAB_H
#define IOHWAB_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 信号标识。 */
typedef uint16 IoHwAb_SignalType;
/** @brief 信号种类。 */
typedef uint8 IoHwAb_SignalKindType;
#define IOHWAB_KIND_DIGITAL_IN   ((IoHwAb_SignalKindType)0U)
#define IOHWAB_KIND_DIGITAL_OUT  ((IoHwAb_SignalKindType)1U)
#define IOHWAB_KIND_ANALOG_IN    ((IoHwAb_SignalKindType)2U)
#define IOHWAB_KIND_PWM_OUT      ((IoHwAb_SignalKindType)3U)
#define IOHWAB_SIGNAL_INVALID    ((IoHwAb_SignalType)0xFFFFU)

/** @brief 初始化。 */
void IoHwAb_Init(void);
/** @brief 读数字信号。 */
Std_ReturnType IoHwAb_ReadDigital(IoHwAb_SignalType signal, boolean *value);
/** @brief 写数字信号。 */
Std_ReturnType IoHwAb_WriteDigital(IoHwAb_SignalType signal, boolean value);
/** @brief 读模拟信号。 */
Std_ReturnType IoHwAb_ReadAnalog(IoHwAb_SignalType signal, uint16 *value);
/** @brief 写 PWM 占空比（0..100）。 */
Std_ReturnType IoHwAb_WritePwm(IoHwAb_SignalType signal, uint8 dutyPercent);
/** @brief 读取版本信息。 */
void IoHwAb_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：PWM 输出（目标板实现）。 */
void IoHwAb_Hal_WritePwm(uint8 channel, uint8 dutyPercent);

#ifdef __cplusplus
}
#endif

#endif /* IOHWAB_H */
