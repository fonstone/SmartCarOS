/**
 * @file    SecOC.h
 * @brief   SmartCarOs 安全车载通信（Secure Onboard Communication）。
 *
 * 发送：在应用 PDU 后追加 4 字节新鲜度值与 4 字节截断 MAC，经 PduR 下发。
 * 接收：校验 MAC 与新鲜度抗重放窗口，通过后把原始载荷上送 Com。
 */

#ifndef SECOC_H
#define SECOC_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 安全 PDU 数量。 */
#define SECOC_NUM_PDU               ((uint16)BSW_CFG_SECOC_MAX_PDU)
/** @brief 单个安全 PDU 的最大长度（含附加信息，字节）。 */
#define SECOC_MAX_PDU_LEN           ((uint16)64U)
/** @brief 新鲜度值长度（字节）。 */
#define SECOC_FRESHNESS_LEN         ((uint8)4U)
/** @brief 截断 MAC 长度（字节）。 */
#define SECOC_MAC_LEN               ((uint8)4U)
/** @brief 安全附加信息总长度（字节）。 */
#define SECOC_OVERHEAD_LEN          ((uint16)8U)

/** @brief 安全事件：MAC 校验失败。 */
#define SECOC_EVENT_MAC_FAILURE     ((uint16)0x0101U)
/** @brief 安全事件：检测到重放。 */
#define SECOC_EVENT_REPLAY          ((uint16)0x0102U)
/** @brief 安全事件：发送失败。 */
#define SECOC_EVENT_TX_FAILURE      ((uint16)0x0103U)

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define SECOC_API_INIT              ((uint8)0x00U)
#define SECOC_API_DEINIT            ((uint8)0x01U)
#define SECOC_API_GET_VERSION_INFO  ((uint8)0x02U)
#define SECOC_API_MAIN_FUNCTION     ((uint8)0x03U)
#define SECOC_API_TRANSMIT          ((uint8)0x04U)
#define SECOC_API_RX_INDICATION     ((uint8)0x05U)
#define SECOC_API_VERIFY_STATUS     ((uint8)0x06U)

/**
 * @brief  初始化 SecOC，复位各 PDU 的校验状态与统计。
 */
void SecOC_Init(void);

/**
 * @brief  反初始化 SecOC。
 */
void SecOC_DeInit(void);

/**
 * @brief  周期主函数：老化上一次校验结果。
 */
void SecOC_MainFunction(void);

/**
 * @brief  安全发送：附加新鲜度与 MAC 后交给 PduR。
 * @param  SecOCPduId 安全 PDU 标识。
 * @param  PduInfoPtr 应用数据（未受保护的载荷）。
 * @return E_OK 已提交发送；E_NOT_OK 参数错误、未初始化或底层失败。
 */
Std_ReturnType SecOC_Transmit(PduIdType SecOCPduId,
                              const PduInfoType *PduInfoPtr);

/**
 * @brief  安全接收指示：验 MAC、查重放，通过后转发给 Com。
 * @param  SecOCPduId 安全 PDU 标识。
 * @param  PduInfoPtr 收到的安全帧（载荷 + 新鲜度 + MAC）。
 */
void SecOC_RxIndication(PduIdType SecOCPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  查询某安全 PDU 最近一次接收校验结果。
 * @param  SecOCPduId 安全 PDU 标识。
 * @return E_OK 最近一次校验通过；E_NOT_OK 未通过或已老化。
 */
Std_ReturnType SecOC_VerifyStatus(PduIdType SecOCPduId);

/**
 * @brief  读取累计 MAC 校验失败次数。
 * @return 失败次数。
 */
uint32 SecOC_GetAuthFailureCount(void);

/**
 * @brief  读取累计重放拒绝次数。
 * @return 重放次数。
 */
uint32 SecOC_GetReplayCount(void);

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void SecOC_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* SECOC_H */
