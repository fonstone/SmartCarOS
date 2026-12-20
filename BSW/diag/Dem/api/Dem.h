/**
 * @file    Dem.h
 * @brief   SmartCarOs 诊断事件管理（Diagnostic Event Manager）。
 *
 * Dem 负责事件去抖、DTC 状态字节维护、老化、冻结帧与 NvM 持久化。
 * DTC 状态字节位定义遵循 ISO 14229-1（UDS），事件与 DTC 一一映射，
 * 共配置 16 个事件 / 16 个 DTC。
 */

#ifndef DEM_H
#define DEM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 事件 ID。 */
typedef uint16 Dem_EventIdType;

/** @brief 配置的事件数量。 */
#define DEM_NUM_EVENTS                  ((uint8)16U)
/** @brief 配置的 DTC 数量（与事件一一映射）。 */
#define DEM_NUM_DTC                     ((uint8)16U)
/** @brief 冻结帧长度（字节）。 */
#define DEM_FREEZE_FRAME_SIZE           ((uint8)4U)
/** @brief Dem 持久化使用的 NvM 块号。 */
#define DEM_NVM_BLOCK_ID                ((uint16)1U)

/*------------------------------------------------------------------------------
 * 事件上报状态（Dem_ReportErrorStatus 的 EventStatus 参数）
 *----------------------------------------------------------------------------*/
#define DEM_EVENT_STATUS_PASSED         ((uint8)0x00U)  /**< 测试通过。 */
#define DEM_EVENT_STATUS_FAILED         ((uint8)0x01U)  /**< 测试失败。 */
#define DEM_EVENT_STATUS_PREPASSED      ((uint8)0x02U)  /**< 预通过。 */
#define DEM_EVENT_STATUS_PREFAILED      ((uint8)0x03U)  /**< 预失败。 */

/*------------------------------------------------------------------------------
 * UDS DTC 状态字节位定义（ISO 14229-1）
 *----------------------------------------------------------------------------*/
#define DEM_STATUS_TEST_FAILED                          ((uint8)0x01U)
#define DEM_STATUS_TEST_FAILED_THIS_OPERATION_CYCLE     ((uint8)0x02U)
#define DEM_STATUS_PENDING_DTC                          ((uint8)0x04U)
#define DEM_STATUS_CONFIRMED_DTC                        ((uint8)0x08U)
#define DEM_STATUS_TEST_NOT_COMPLETED_SINCE_LAST_CLEAR  ((uint8)0x10U)
#define DEM_STATUS_TEST_FAILED_SINCE_LAST_CLEAR         ((uint8)0x20U)
#define DEM_STATUS_TEST_NOT_COMPLETED_THIS_OPERATION_CYCLE ((uint8)0x40U)
#define DEM_STATUS_WARNING_INDICATOR_REQUESTED          ((uint8)0x80U)

/**
 * @brief  初始化诊断事件管理。
 *
 * 复位事件状态并从 NvM 块 1 恢复 DTC 状态；同时开启一个新的运行循环
 * （清除 testFailedThisOperationCycle 位）。
 */
void Dem_Init(void);

/**
 * @brief  反初始化诊断事件管理。
 */
void Dem_DeInit(void);

/**
 * @brief  查询是否已初始化。
 */
boolean Dem_IsInitialized(void);

/**
 * @brief  周期主函数：时间戳推进及脏数据持久化。
 */
void Dem_MainFunction(void);

/**
 * @brief  上报事件状态（带去抖）。
 * @param  EventId     事件 ID（0..15）。
 * @param  EventStatus DEM_EVENT_STATUS_*。
 * @return E_OK 表示事件已处理。
 */
Std_ReturnType Dem_ReportErrorStatus(uint16 EventId, uint8 EventStatus);

/**
 * @brief  读取事件状态字节。
 * @param  EventId 事件 ID。
 * @param  status  输出 DTC 状态字节。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Dem_GetEventStatus(uint16 EventId, uint8 *status);

/**
 * @brief  读取存在故障记录的 DTC 数量（忽略仅含未完成位的初始状态）。
 * @param  count 输出 DTC 数量。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Dem_GetNumberOfDTC(uint16 *count);

/**
 * @brief  按索引读取配置的 DTC 及其状态。
 * @param  index  0..15 的 DTC 索引。
 * @param  dtc    输出 3 字节 DTC 值（uint32 低 24 位有效）。
 * @param  status 输出 DTC 状态字节。
 * @return E_OK 表示索引有效。
 */
Std_ReturnType Dem_GetDTCByIndex(uint8 index, uint32 *dtc, uint8 *status);

/**
 * @brief  清除指定 DTC（0xFFFFFFFF 表示清除全部）。
 * @param  dtc DTC 值或 DEM_DTC_ALL。
 * @return E_OK 表示已清除。
 */
Std_ReturnType Dem_ClearDTC(uint32 dtc);

/** @brief 规范兼容别名（小写 tc）。 */
Std_ReturnType Dem_ClearDtc(uint32 dtc);

/**
 * @brief  驾驶循环结束：清除本循环失败位并推进已恢复故障老化。
 */
void Dem_CycleEnd(void);

/**
 * @brief  按 DTC 值读取状态字节。
 * @param  dtc    3 字节 DTC 值。
 * @param  status 输出 DTC 状态字节。
 * @return E_OK 表示 DTC 存在。
 */
Std_ReturnType Dem_GetDTCStatus(uint32 dtc, uint8 *status);

/**
 * @brief  读取事件冻结帧（4 字节：去抖计数、失败次数、时间戳、状态）。
 * @param  EventId 事件 ID。
 * @param  buffer  输出缓冲区，至少 DEM_FREEZE_FRAME_SIZE 字节。
 * @param  length  缓冲区长度。
 * @return E_OK 表示冻结帧有效。
 */
Std_ReturnType Dem_GetFreezeFrame(uint16 EventId, uint8 *buffer, uint8 length);

/**
 * @brief  按 DTC 值读取冻结帧数据（规范接口）。
 * @param  DtcCode  3 字节 DTC 值。
 * @param  FrameNum 冻结帧号（当前支持 0/1）。
 * @param  pData    输出缓冲区，至少 4 字节。
 * @param  pDataLen 输出实际长度。
 * @return E_OK 表示冻结帧有效。
 */
Std_ReturnType Dem_GetFreezeFrameData(uint32 DtcCode, uint8 FrameNum,
                                      uint8 *pData, uint16 *pDataLen);

/**
 * @brief  按 DTC 值读取扩展数据（失败次数/老化计数/时间戳/状态）。
 */
Std_ReturnType Dem_GetExtendedData(uint32 DtcCode, uint8 *pData,
                                   uint8 *pDataLen);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出版本信息。
 */
void Dem_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* DEM_H */
