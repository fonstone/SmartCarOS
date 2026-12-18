/**
 * @file    FiM.h
 * @brief   SmartCarOs 功能禁止管理（Function Inhibition Manager）。
 *
 * 每个功能（Fid）最多关联 2 个 DTC；任一关联 DTC 处于 confirmed 状态时，
 * 该功能被禁止。FiM 周期查询 Dem，并支持上层手动覆盖权限。
 */

#ifndef FIM_H
#define FIM_H

#include "Std_Types.h"
#include "Bsw_Config.h"
#include "Dem.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 配置的功能数量。 */
#define FIM_NUM_FUNCTIONS               ((uint8)16U)

/* FiM_GetFunctionStatus 输出的状态位。 */
#define FIM_STATUS_INHIBITED            ((uint8)0x01U)  /**< 功能被禁止。 */
#define FIM_STATUS_PERMITTED            ((uint8)0x02U)  /**< 功能被允许。 */
#define FIM_STATUS_OVERRIDE_ACTIVE      ((uint8)0x04U)  /**< 存在手动覆盖。 */

/**
 * @brief  初始化功能禁止管理（清空手动覆盖）。
 */
void FiM_Init(void);

/**
 * @brief  周期主函数：重新评估全部功能的权限。
 */
void FiM_MainFunction(void);

/**
 * @brief  查询功能权限。
 * @param  Fid        功能 ID（0..15）。
 * @param  Permission 输出 TRUE 表示允许，FALSE 表示禁止。
 * @return E_OK 表示查询成功。
 */
Std_ReturnType FiM_GetFunctionPermission(uint16 Fid, boolean *Permission);

/**
 * @brief  手动设置功能权限（覆盖 Dem 评估结果，直到重新初始化）。
 * @param  Fid        功能 ID（0..15）。
 * @param  Permission TRUE 允许，FALSE 禁止。
 * @return E_OK 表示设置成功。
 */
Std_ReturnType FiM_SetFunctionPermission(uint16 Fid, boolean Permission);

/**
 * @brief  查询功能状态位（FIM_STATUS_*）。
 * @param  Fid    功能 ID（0..15）。
 * @param  status 输出状态位。
 * @return E_OK 表示查询成功。
 */
Std_ReturnType FiM_GetFunctionStatus(uint16 Fid, uint8 *status);

/**
 * @brief  Dem 事件状态变化时更新相关功能抑制状态。
 */
void FiM_EventStatusUpdate(Dem_EventIdType EventId, uint8 Status);

/**
 * @brief  读取当前被禁止的功能数量。
 */
Std_ReturnType FiM_GetInhibitedCount(uint16 *count);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出版本信息。
 */
void FiM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* FIM_H */
