/**
 * @file    Can.h
 * @brief   SmartCarOs CAN 控制器驱动（MCAL Can）。
 */

#ifndef CAN_H
#define CAN_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 控制器号。 */
typedef uint8 Can_ControllerType;
/** @brief 硬件对象句柄。 */
typedef uint8 Can_HwHandleType;
/** @brief CAN 标识。 */
typedef uint32 Can_IdType;

/** @brief 控制器状态。 */
typedef uint8 Can_StateType;
#define CAN_CS_UNINIT   ((Can_StateType)0U)
#define CAN_CS_STARTED  ((Can_StateType)1U)
#define CAN_CS_STOPPED  ((Can_StateType)2U)
#define CAN_CS_SLEEP    ((Can_StateType)3U)

/** @brief 控制器模式。 */
typedef uint8 Can_ControllerModeType;
#define CAN_MODE_NORMAL     ((Can_ControllerModeType)0U)
#define CAN_MODE_SILENT     ((Can_ControllerModeType)1U)
#define CAN_MODE_LOOPBACK   ((Can_ControllerModeType)2U)

/** @brief 返回值。 */
typedef uint8 Can_ReturnType;
#define CAN_OK      ((Can_ReturnType)0U)
#define CAN_NOT_OK  ((Can_ReturnType)1U)
#define CAN_BUSY    ((Can_ReturnType)2U)

/** @brief 待发送 PDU。 */
typedef struct Can_PduType_tag {
    Can_IdType id;
    uint8      length;
    uint8      data[8];
    boolean    extended;
    boolean    remote;
} Can_PduType;

/** @brief 初始化。 */
void Can_Init(void);
/** @brief 反初始化。 */
void Can_DeInit(void);
/** @brief 写发送对象。 */
Can_ReturnType Can_Write(Can_HwHandleType Hth, const Can_PduType *PduInfo);
/** @brief 取消指定发送对象的待发队列。 */
Can_ReturnType Can_CancelTx(Can_HwHandleType Hth);
/** @brief 设置控制器模式。 */
Can_ReturnType Can_SetControllerMode(Can_ControllerType controller,
                                     Can_ControllerModeType mode);
/** @brief 读取控制器模式。 */
Can_ControllerModeType Can_GetControllerMode(Can_ControllerType controller);
/** @brief 读控制器状态。 */
Can_StateType Can_GetControllerState(Can_ControllerType controller);
/** @brief 周期发送处理。 */
void Can_MainFunction_Write(void);
/** @brief 周期接收处理。 */
void Can_MainFunction_Read(void);
/** @brief 读取版本信息。 */
void Can_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：把帧放到总线上（目标板实现）。 */
Can_ReturnType Can_Hal_Transmit(uint8 controller, const Can_PduType *pdu);

#ifdef __cplusplus
}
#endif

#endif /* CAN_H */
