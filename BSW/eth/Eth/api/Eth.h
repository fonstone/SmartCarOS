/**
 * @file    Eth.h
 * @brief   SmartCarOs 以太网控制器驱动（Ethernet Driver）。
 *
 * 管理 2 个以太网控制器：支持 VLAN 标准帧长（含 802.1Q 预留）、优先级发送环、
 * 控制器模式/链路状态与统计。硬件相关动作由 Eth_Hal_* 弱符号完成。
 */

#ifndef ETH_H
#define ETH_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 控制器数量（由全局配置裁剪）。 */
#define ETH_NUM_CONTROLLER      ((uint8)BSW_CFG_ETH_MAX_CONTROLLER)
/** @brief 最大以太网帧长（含 VLAN 头预留，不含 FCS）。 */
#define ETH_MAX_FRAME_LEN       ((uint16)1522U)
/** @brief 兼容别名。 */
#define ETH_FRAME_SIZE          ETH_MAX_FRAME_LEN
/** @brief 每控制器发送环深度。 */
#define ETH_TX_RING_SIZE        ((uint8)8U)
/** @brief 单次主函数最多处理的发送帧数。 */
#define ETH_TX_BURST            ((uint8)4U)
/** @brief 最大优先级数。 */
#define ETH_NUM_PRIORITIES      ((uint8)8U)

/** @brief 控制器模式。 */
typedef uint8 Eth_ModeType;
#define ETH_MODE_DOWN           ((Eth_ModeType)0U)
#define ETH_MODE_ACTIVE         ((Eth_ModeType)1U)

/** @brief 控制器运行统计。 */
typedef struct Eth_StatisticsType_tag {
    uint32 TxFrames;        /**< 已成功交给硬件的帧数。 */
    uint32 TxDropped;       /**< 发送环满被丢弃的帧数。 */
    uint32 RxFrames;        /**< 上送 EthIf 的接收帧数。 */
    uint32 RxDiscarded;     /**< 长度非法被丢弃的接收帧数。 */
    uint32 TxBytes;         /**< 发送字节数。 */
    uint32 RxBytes;         /**< 接收字节数。 */
} Eth_StatisticsType;

/**
 * @brief  初始化以太网驱动。
 */
void Eth_Init(void);

/**
 * @brief  反初始化以太网驱动，控制器回到 DOWN。
 */
void Eth_DeInit(void);

/**
 * @brief  周期主函数：排空发送环并轮询接收。
 */
void Eth_MainFunction(void);

/**
 * @brief  发送一帧（默认优先级 0）。
 */
Std_ReturnType Eth_Transmit(uint8 controller, const uint8 *data, uint16 len);

/**
 * @brief  带优先级发送一帧。
 * @param  priority 0..ETH_NUM_PRIORITIES-1。
 */
Std_ReturnType Eth_TransmitWithPriority(uint8 controller, uint8 priority,
                                        const uint8 *data, uint16 len);

/**
 * @brief  带优先级与发送确认句柄发送一帧（HAL 完成时回调 EthIf_TxConfirmation）。
 */
Std_ReturnType Eth_TransmitWithHandle(uint8 controller, uint8 priority,
                                      PduIdType txHandle,
                                      const uint8 *data, uint16 len);

/** @brief 设置控制器模式。 */
Std_ReturnType Eth_SetControllerMode(uint8 controller, uint8 mode);

/** @brief 读取控制器模式。 */
Std_ReturnType Eth_GetControllerMode(uint8 controller, uint8 *mode);

/** @brief 读取控制器链路状态（由 HAL 提供）。 */
boolean Eth_GetLinkState(uint8 controller);

/** @brief 读取控制器 MAC 地址（由 HAL 提供）。 */
void Eth_GetMacAddr(uint8 controller, uint8 *mac);

/** @brief 读取控制器统计。 */
Std_ReturnType Eth_GetStatistics(uint8 controller, Eth_StatisticsType *stats);

/** @brief 读取版本信息。 */
void Eth_GetVersionInfo(Std_VersionInfoType *versioninfo);

/** @brief HAL：发送一帧（弱符号，默认直接成功）。 */
Std_ReturnType Eth_Hal_Transmit(uint8 controller, const uint8 *data, uint16 len);

/** @brief HAL：读取 MAC 地址（弱符号，默认 02:00:00:00:00:0x）。 */
void Eth_Hal_GetMacAddr(uint8 controller, uint8 *mac);

/** @brief HAL：轮询接收一帧（弱符号，默认无帧）。 */
boolean Eth_Hal_Receive(uint8 controller, uint8 *data, uint16 *len);

/** @brief HAL：读取链路状态（弱符号，默认 TRUE）。 */
boolean Eth_Hal_GetLinkState(uint8 controller);

/** @brief HAL：切换控制器模式（弱符号，默认成功）。 */
Std_ReturnType Eth_Hal_SetControllerMode(uint8 controller, uint8 mode);

#ifdef __cplusplus
}
#endif

#endif /* ETH_H */
