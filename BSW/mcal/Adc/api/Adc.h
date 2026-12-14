/**
 * @file    Adc.h
 * @brief   SmartCarOs 模数转换驱动（MCAL Adc）。
 */

#ifndef ADC_H
#define ADC_H

#include "Std_Types.h"
#include "Bsw_Config.h"

/** @brief 组号。 */
typedef uint8 Adc_GroupType;
/** @brief 转换结果。 */
typedef uint16 Adc_ValueGroupType;
/** @brief 组状态。 */
typedef uint8 Adc_StatusType;

#define ADC_IDLE                ((Adc_StatusType)0U)
#define ADC_BUSY                ((Adc_StatusType)1U)
#define ADC_COMPLETED           ((Adc_StatusType)2U)
#define ADC_STREAM_COMPLETED    ((Adc_StatusType)3U)

/** @brief 初始化 Adc。 */
void Adc_Init(void);
/** @brief 反初始化。 */
void Adc_DeInit(void);
/** @brief 绑定结果缓冲。 */
Std_ReturnType Adc_SetupResultBuffer(Adc_GroupType Group,
                                     Adc_ValueGroupType *DataBufferPtr);
/** @brief 启动组转换。 */
void Adc_StartGroupConversion(Adc_GroupType Group);
/** @brief 停止组转换。 */
void Adc_StopGroupConversion(Adc_GroupType Group);
/** @brief 读取组结果。 */
Std_ReturnType Adc_ReadGroup(Adc_GroupType Group,
                             Adc_ValueGroupType *DataBufferPtr);
/** @brief 读取组状态。 */
Adc_StatusType Adc_GetGroupStatus(Adc_GroupType Group);
/** @brief 读取版本信息。 */
void Adc_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：读取物理通道原始值（目标板实现）。 */
Adc_ValueGroupType Adc_Hal_ReadChannel(uint8 channel);

#endif /* ADC_H */
