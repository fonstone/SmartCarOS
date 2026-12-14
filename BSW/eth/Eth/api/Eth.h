/**
 * @file    Eth.h
 * @brief   SmartCarOs 以太网控制器驱动（Ethernet Driver）。
 *
 * 管理 2 个以太网控制器：单帧最长 64 字节，每控制器 8 深度发送环。
 * 与硬件相关的动作由 Eth_Hal_* 弱符号完成，主机构建使用默认空实现，
 * 目标板可提供同名强符号覆盖。
 */

#ifndef ETH_H
#define ETH_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 控制器数量（由全局配置裁剪）。 */
#define ETH_NUM_CONTROLLER      ((uint8)BSW_CFG_ETH_MAX_CONTROLLER)
/** @brief 最大以太网帧长（字节）。 */
#define ETH_FRAME_SIZE          ((uint16)64U)
/** @brief 每控制器发送环深度。 */
#define ETH_TX_RING_SIZE        ((uint8)8U)
/** @brief 单次主函数最多处理的发送帧数。 */
#define ETH_TX_BURST            ((uint8)4U)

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
} Eth_StatisticsType;

/**
 * @brief  初始化以太网驱动。
 *
 * 清空发送环与统计，两个控制器默认进入 ACTIVE 模式，便于主机验证；
 * EthSM 可在运行期通过 EthIf_SetControllerMode 改变模式。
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
 * @brief  发送一帧。
 * @param  controller 控制器号（0..ETH_NUM_CONTROLLER-1）。
 * @param  data       帧数据（不含以太网前导码）。
 * @param  len        帧长（1..ETH_FRAME_SIZE）。
 * @return E_OK 表示已进入发送环。
 */
Std_ReturnType Eth_Transmit(uint8 controller, const uint8 *data, uint16 len);

/**
 * @brief  设置控制器模式。
 * @param  controller 控制器号。
 * @param  mode       ETH_MODE_DOWN 或 ETH_MODE_ACTIVE。
 * @return E_OK 表示模式已生效。
 */
Std_ReturnType Eth_SetControllerMode(uint8 controller, uint8 mode);

/**
 * @brief  读取控制器模式。
 * @param  controller 控制器号。
 * @param  mode       输出模式。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Eth_GetControllerMode(uint8 controller, uint8 *mode);

/**
 * @brief  读取控制器 MAC 地址（由 HAL 提供）。
 * @param  controller 控制器号。
 * @param  mac        输出缓冲，至少 6 字节。
 */
void Eth_GetMacAddr(uint8 controller, uint8 *mac);

/**
 * @brief  读取控制器统计。
 * @param  controller 控制器号。
 * @param  stats      输出统计。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Eth_GetStatistics(uint8 controller, Eth_StatisticsType *stats);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void Eth_GetVersionInfo(Std_VersionInfoType *versioninfo);

/**
 * @brief  HAL：发送一帧（弱符号，默认直接成功）。
 * @return E_OK 表示硬件已接收该帧。
 */
Std_ReturnType Eth_Hal_Transmit(uint8 controller, const uint8 *data, uint16 len);

/**
 * @brief  HAL：读取 MAC 地址（弱符号，默认返回 02:00:00:00:00:0x）。
 * @param  controller 控制器号。
 * @param  mac        输出缓冲，至少 6 字节。
 */
void Eth_Hal_GetMacAddr(uint8 controller, uint8 *mac);

/**
 * @brief  HAL：轮询接收一帧（弱符号，默认无帧）。
 * @param  controller 控制器号。
 * @param  data       输出缓冲，至少 ETH_FRAME_SIZE 字节。
 * @param  len        输出帧长。
 * @return TRUE 表示收到一帧。
 */
boolean Eth_Hal_Receive(uint8 controller, uint8 *data, uint16 *len);

#ifdef __cplusplus
}
#endif

#endif /* ETH_H */
