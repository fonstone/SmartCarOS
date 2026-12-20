/**
 * @file    E2E.h
 * @brief   SmartCarOs 端到端保护（End-to-End Protection，Profile 01/02）。
 *
 * 帧布局（两种 Profile 共用前两个字节）：
 *   byte0：高 4 位为 Data ID 高半字节，低 4 位为 4 位滚动计数器；
 *   byte1：Data ID 低字节；
 *   byte2：Profile 01 的 CRC-8；Profile 02 的 CRC-16 高字节，byte3 为低字节。
 *
 * Profile 01 使用 CRC-8/SAE-J1850（poly 0x1D、init 0xFF、xorout 0xFF），
 * Profile 02 使用 CRC-16/CCITT-FALSE（poly 0x1021、init 0xFFFF）。
 * CRC 计算时计数器半字节与 CRC 字节本身按 0 处理。
 */

#ifndef E2E_H
#define E2E_H

#include "Std_Types.h"
#include "Bsw_Config.h"
#include "Csm.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief Profile 01 标识。 */
#define E2E_PROFILE_01              ((uint8)1U)
/** @brief Profile 02 标识。 */
#define E2E_PROFILE_02              ((uint8)2U)
/** @brief Profile 03 标识（32 位计数器 + CRC32）。 */
#define E2E_PROFILE_03              ((uint8)3U)
/** @brief Profile 05 标识（16 位计数器 + CMAC16）。 */
#define E2E_PROFILE_05              ((uint8)5U)

/** @brief Profile 01 头部长度（字节）。 */
#define E2E_PROFILE01_HEADER_LEN    ((uint16)3U)
/** @brief Profile 02 头部长度（字节）。 */
#define E2E_PROFILE02_HEADER_LEN    ((uint16)4U)
/** @brief Profile 03 头部长度（字节：DataID2 + 计数器4 + CRC32 4）。 */
#define E2E_PROFILE03_HEADER_LEN    ((uint16)10U)
/** @brief Profile 05 头部长度（字节：DataID2 + 计数器2 + CMAC16）。 */
#define E2E_PROFILE05_HEADER_LEN    ((uint16)20U)

/** @brief Profile 01 的 Data ID。 */
#define E2E_DATA_ID_PROFILE01       ((uint16)0x0001U)
/** @brief Profile 02 的 Data ID。 */
#define E2E_DATA_ID_PROFILE02       ((uint16)0x0002U)
/** @brief Profile 03 的 Data ID。 */
#define E2E_DATA_ID_PROFILE03       ((uint16)0x0003U)
/** @brief Profile 05 的 Data ID。 */
#define E2E_DATA_ID_PROFILE05       ((uint16)0x0005U)

/** @brief Profile 05 使用的 Csm MAC 服务。 */
#define E2E_PROFILE05_MAC_SERVICE   CSM_SERVICE_SECOC_CMAC

/** @brief 校验状态。 */
typedef uint8 E2E_StatusType;
typedef E2E_StatusType E2E_CheckStatusType;
/** @brief 计数器连续，数据有效。 */
#define E2E_STATUS_OK               ((E2E_StatusType)0U)
/** @brief 重复帧（计数器与上一帧相同）。 */
#define E2E_STATUS_REPEATED         ((E2E_StatusType)1U)
/** @brief 计数器跳变（可能丢帧）。 */
#define E2E_STATUS_WRONGSEQUENCE    ((E2E_StatusType)2U)
/** @brief CRC 错误或长度不足。 */
#define E2E_STATUS_ERROR            ((E2E_StatusType)3U)
/** @brief 连续丢失超过 maxLostCnt。 */
#define E2E_STATUS_LOST             ((E2E_StatusType)4U)
/** @brief 规范别名：CRC 错误。 */
#define E2E_STATUS_WRONG_CRC        E2E_STATUS_ERROR

/** @brief 单条端到端保护配置。 */
typedef struct E2E_ConfigType_tag {
    uint8  profile;      /**< E2E_PROFILE_*。 */
    uint16 dataLen;      /**< 受保护帧总长度（含 E2E 头）。 */
    uint8  maxLostCnt;   /**< 最大允许连续丢失计数。 */
    uint32 crcPoly;      /**< 0=使用 Profile 标准多项式。 */
} E2E_ConfigType;

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define E2E_API_INIT                ((uint8)0x00U)
#define E2E_API_GET_VERSION_INFO    ((uint8)0x01U)
#define E2E_API_PROTECT             ((uint8)0x02U)
#define E2E_API_CHECK               ((uint8)0x03U)
#define E2E_API_PROTECT_EX          ((uint8)0x04U)
#define E2E_API_CHECK_EX            ((uint8)0x05U)
#define E2E_API_SET_CONFIG          ((uint8)0x06U)
#define E2E_API_GET_CONFIG          ((uint8)0x07U)
#define E2E_API_PROTECT_STATE       ((uint8)0x08U)
#define E2E_API_CHECK_STATE         ((uint8)0x09U)

/**
 * @brief  初始化端到端保护模块。
 */
void E2E_Init(void);

/**
 * @brief  为数据添加端到端保护头（Data ID、计数器、CRC）。
 * @param  profile  E2E_PROFILE_01 / E2E_PROFILE_02。
 * @param  data     待保护缓冲，头部字节由本函数改写。
 * @param  length   缓冲总长度（含头部）。
 * @param  counter  输入为本帧使用的计数器（0..15），输出自增后的计数器。
 * @return E_OK 成功；E_NOT_OK 参数错误或长度不足。
 */
Std_ReturnType E2E_Protect(uint8 profile, uint8 *data, uint16 length,
                           uint8 *counter);

/**
 * @brief  校验端到端保护头。
 * @param  profile  E2E_PROFILE_01 / E2E_PROFILE_02。
 * @param  data     接收到的数据（含头部）。
 * @param  length   数据长度（含头部）。
 * @param  counter  输入为期望的计数器，输出为下一次期望值。
 * @param  status   输出 E2E_STATUS_* 结果。
 * @return E_OK CRC 正确（status 可能为 OK/REPEATED/WRONGSEQUENCE）；
 *         E_NOT_OK CRC 错误、长度不足或参数错误。
 */
Std_ReturnType E2E_Check(uint8 profile, const uint8 *data, uint16 length,
                         uint8 *counter, uint8 *status);

/**
 * @brief  扩展保护/校验（支持 32 位计数器，Profile 01/02/03/05）。
 */
Std_ReturnType E2E_ProtectEx(uint8 profile, uint8 *data, uint16 length,
                             uint32 *counter);
Std_ReturnType E2E_CheckEx(uint8 profile, const uint8 *data, uint16 length,
                           uint32 *counter, uint8 *status);

/**
 * @brief  配置/读取某 E2E 实例的 Profile/长度/最大丢失数。
 */
Std_ReturnType E2E_SetConfig(uint8 e2eId, const E2E_ConfigType *pConfig);
Std_ReturnType E2E_GetConfig(uint8 e2eId, E2E_ConfigType *pConfig);

/**
 * @brief  按配置表实例执行保护（使用内部 txCounter，长度取 config.dataLen）。
 */
Std_ReturnType E2E_ProtectState(uint8 e2eId, uint8 *pData);

/**
 * @brief  按配置表实例执行校验（使用内部 rxCounter/lostCnt/okState）。
 */
E2E_CheckStatusType E2E_CheckState(uint8 e2eId, const uint8 *pData);

/**
 * @brief  读取 E2E 实例正常状态与丢失计数。
 */
boolean E2E_GetOkState(uint8 e2eId);
uint32 E2E_GetLostCount(uint8 e2eId);

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void E2E_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* E2E_H */
