/**
 * @file    IoHwAb.h
 * @brief   SmartCarOs IO hardware abstraction: signal-to-pin mapping with
 *          direction and inversion support.
 */

#ifndef IOHWAB_H
#define IOHWAB_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint16 IoHwAb_SignalType;
typedef uint8 IoHwAb_SignalKindType;
#define IOHWAB_KIND_DIGITAL_IN   ((IoHwAb_SignalKindType)0U)
#define IOHWAB_KIND_DIGITAL_OUT  ((IoHwAb_SignalKindType)1U)
#define IOHWAB_KIND_ANALOG_IN    ((IoHwAb_SignalKindType)2U)
#define IOHWAB_KIND_PWM_OUT      ((IoHwAb_SignalKindType)3U)
#define IOHWAB_SIGNAL_INVALID    ((IoHwAb_SignalType)0xFFFFU)
#define IOHWAB_MAX_SIGNAL_NUM    ((uint16)8U)

/** @brief Signal-to-pin configuration (port/mask/invert/direction). */
typedef struct IoHwAb_SignalConfigType_tag {
    uint8   portId;
    uint8   pinMask;
    boolean invert;
    boolean isInput;
} IoHwAb_SignalConfigType;

/** @brief Weak default signal table; integration may override. */
extern const IoHwAb_SignalConfigType
    IoHwAb_SignalConfig[IOHWAB_MAX_SIGNAL_NUM];

void IoHwAb_Init(void);
Std_ReturnType IoHwAb_ReadDigital(IoHwAb_SignalType signal, boolean *value);
Std_ReturnType IoHwAb_WriteDigital(IoHwAb_SignalType signal, boolean value);
Std_ReturnType IoHwAb_DigitalRead(uint16 SignalId, boolean *pValue);
Std_ReturnType IoHwAb_DigitalWrite(uint16 SignalId, boolean Value);
Std_ReturnType IoHwAb_DigitalToggle(uint16 SignalId);
Std_ReturnType IoHwAb_ReadAnalog(IoHwAb_SignalType signal, uint16 *value);
Std_ReturnType IoHwAb_WritePwm(IoHwAb_SignalType signal, uint8 dutyPercent);
void IoHwAb_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL: PWM output (target board implementation). */
void IoHwAb_Hal_WritePwm(uint8 channel, uint8 dutyPercent);

#ifdef __cplusplus
}
#endif

#endif /* IOHWAB_H */
