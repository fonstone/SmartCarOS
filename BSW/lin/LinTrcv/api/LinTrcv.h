/**
 * @file    LinTrcv.h
 * @brief   SmartCarOs LIN 收发器驱动（LIN Transceiver Driver）。
 */

#ifndef LINTRCV_H
#define LINTRCV_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief LIN 收发器通道数量。 */
#define LINTRCV_NUM_CHANNELS    ((uint8)BSW_CFG_LIN_MAX_CHANNEL)

/** @brief 工作模式：正常。 */
#define LINTRCV_MODE_NORMAL     ((uint8)0U)
/** @brief 工作模式：待机。 */
#define LINTRCV_MODE_STANDBY    ((uint8)1U)
/** @brief 工作模式：休眠。 */
#define LINTRCV_MODE_SLEEP      ((uint8)2U)

/**
 * @brief  初始化 LIN 收发器驱动。
 *
 * 所有通道进入 NORMAL 模式。
 */
void LinTrcv_Init(void);

/**
 * @brief  设置收发器工作模式。
 * @param  channel 通道号，0..LINTRCV_NUM_CHANNELS-1。
 * @param  mode    LINTRCV_MODE_NORMAL/STANDBY/SLEEP。
 * @return E_OK 表示硬件已接受新模式。
 */
Std_ReturnType LinTrcv_SetOpMode(uint8 channel, uint8 mode);

/**
 * @brief  读取收发器工作模式。
 * @param  channel 通道号。
 * @return 当前模式；通道越界返回 LINTRCV_MODE_SLEEP。
 */
uint8 LinTrcv_GetOpMode(uint8 channel);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲，不可为 NULL_PTR。
 */
void LinTrcv_GetVersionInfo(Std_VersionInfoType *versioninfo);

/**
 * @brief  硬件抽象：设置收发器模式（目标板实现）。
 * @param  channel 通道号。
 * @param  mode    目标模式。
 * @return E_OK 表示硬件已接受。
 */
Std_ReturnType LinTrcv_Hal_SetOpMode(uint8 channel, uint8 mode);

#ifdef __cplusplus
}
#endif

#endif /* LINTRCV_H */
