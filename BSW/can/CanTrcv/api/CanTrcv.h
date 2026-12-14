/**
 * @file    CanTrcv.h
 * @brief   SmartCarOs CAN 收发器驱动（CAN Transceiver）。
 */

#ifndef CANTRCV_H
#define CANTRCV_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 工作模式。 */
typedef uint8 CanTrcv_OpModeType;
#define CANTRCV_MODE_NORMAL     ((CanTrcv_OpModeType)0U)
#define CANTRCV_MODE_STANDBY    ((CanTrcv_OpModeType)1U)
#define CANTRCV_MODE_SLEEP      ((CanTrcv_OpModeType)2U)

/** @brief 初始化。 */
void CanTrcv_Init(void);
/** @brief 设置工作模式。 */
Std_ReturnType CanTrcv_SetOpMode(uint8 transceiver, CanTrcv_OpModeType mode);
/** @brief 读取工作模式。 */
CanTrcv_OpModeType CanTrcv_GetOpMode(uint8 transceiver);
/** @brief 读取唤醒原因。 */
uint8 CanTrcv_GetBusWuReason(uint8 transceiver);
/** @brief 周期主函数。 */
void CanTrcv_MainFunction(void);
/** @brief 读取版本信息。 */
void CanTrcv_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：模式切换（目标板实现）。 */
Std_ReturnType CanTrcv_Hal_SetOpMode(uint8 transceiver, CanTrcv_OpModeType mode);

#ifdef __cplusplus
}
#endif

#endif /* CANTRCV_H */
