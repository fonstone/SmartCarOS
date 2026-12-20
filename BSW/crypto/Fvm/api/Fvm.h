/**
 * @file    Fvm.h
 * @brief   SmartCarOs 新鲜度值管理（Freshness Value Manager）。
 *
 * 为 SecOC 维护每个 PDU 的单调计数器与新鲜度值，并通过 NvM 块 2 持久化；
 * NvM 块 2 为 4 字节，保存"全局新鲜度基准"（所有 PDU 计数器的最大值），
 * 重启后各 PDU 从该基准继续递增，保证不会回退。接收侧提供 32 位滑动
 * 窗口做抗重放检查。
 */

#ifndef FVM_H
#define FVM_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 管理的 PDU 数量。 */
#define FVM_NUM_PDU             ((uint16)16U)
/** @brief 新鲜度值长度（字节）。 */
#define FVM_FRESHNESS_LEN       ((uint32)4U)
/** @brief 持久化使用的 NvM 块号（块长 4 字节）。 */
#define FVM_NVM_BLOCK_ID        ((uint16)2U)
/** @brief 抗重放窗口宽度。 */
#define FVM_WINDOW_SIZE         ((uint32)32U)

/** @brief 新鲜度校验结果。 */
typedef uint8 Fvm_CheckResultType;
/** @brief 新值，可接受。 */
#define FVM_CHECK_FRESH         ((Fvm_CheckResultType)0U)
/** @brief 重复帧（窗口内已出现）。 */
#define FVM_CHECK_REPEATED      ((Fvm_CheckResultType)1U)
/** @brief 过旧（超出窗口）。 */
#define FVM_CHECK_TOO_OLD       ((Fvm_CheckResultType)2U)
/** @brief PDU 未启用。 */
#define FVM_CHECK_DISABLED      ((Fvm_CheckResultType)3U)
/** @brief 前向跳变超过最大允许差值。 */
#define FVM_CHECK_OUT_OF_GAP    ((Fvm_CheckResultType)4U)

/** @brief 单个新鲜度计数器静态/运行配置。 */
typedef struct Fvm_ConfigType_tag {
    uint32 fvmId;          /**< 新鲜度 ID。 */
    uint8  len;            /**< 计数器长度：1/2/4 字节。 */
    uint32 initValue;      /**< 初始值/溢出复位值。 */
    uint32 overflowThr;    /**< 溢出阈值，达到触发密钥更新。 */
    uint16 nvmBlockId;     /**< 持久化块号（默认 2 为全局基准块）。 */
    uint8  persistStep;    /**< 持久化步长（主函数周期阈值）。 */
} Fvm_ConfigType;

/** @brief Fvm 运行统计。 */
typedef struct Fvm_StatisticsType_tag {
    uint32 Increments;
    uint32 Checks;
    uint32 Fresh;
    uint32 Repeated;
    uint32 TooOld;
    uint32 OutOfGap;
    uint32 Overflows;
    uint32 Persists;
    uint32 Restores;
} Fvm_StatisticsType;

/*==============================================================================
 * API 标识（Det 上报用）
 *============================================================================*/
#define FVM_API_INIT                ((uint8)0x00U)
#define FVM_API_GET_VERSION_INFO    ((uint8)0x01U)
#define FVM_API_MAIN_FUNCTION       ((uint8)0x02U)
#define FVM_API_GET_FRESHNESS       ((uint8)0x03U)
#define FVM_API_SET_FRESHNESS       ((uint8)0x04U)
#define FVM_API_GET_COUNTER         ((uint8)0x05U)
#define FVM_API_SYNC_FRESHNESS      ((uint8)0x06U)
#define FVM_API_CHECK_FRESHNESS     ((uint8)0x07U)
#define FVM_API_GET_AND_INCREMENT   ((uint8)0x08U)
#define FVM_API_GET_LOCAL_VALUE     ((uint8)0x09U)
#define FVM_API_UPDATE_LOCAL_VALUE  ((uint8)0x0AU)
#define FVM_API_CHECK_VALUE         ((uint8)0x0BU)
#define FVM_API_SYNC_VALUE          ((uint8)0x0CU)
#define FVM_API_SET_CONFIG          ((uint8)0x0DU)
#define FVM_API_GET_CONFIG          ((uint8)0x0EU)
#define FVM_API_GET_STATISTICS      ((uint8)0x0FU)

/**
 * @brief  初始化新鲜度管理器：发起 NvM 恢复请求，复位抗重放窗口。
 *
 * NvM 读为异步操作，恢复结果由 Fvm_MainFunction 轮询并应用。
 */
void Fvm_Init(void);

/**
 * @brief  周期主函数：应用 NvM 恢复结果，并按周期持久化计数器基准。
 */
void Fvm_MainFunction(void);

/**
 * @brief  读取当前新鲜度值（发送侧使用）。
 * @param  pduId 新鲜度 PDU 标识。
 * @param  value 输出新鲜度值。
 * @return E_OK 成功；E_NOT_OK 参数错误或未初始化。
 */
Std_ReturnType Fvm_GetFreshnessValue(uint16 pduId, uint32 *value);

/**
 * @brief  强制设置新鲜度值（用于与主节点同步）。
 * @param  pduId 新鲜度 PDU 标识。
 * @param  value 新的新鲜度值。
 * @return E_OK 成功；E_NOT_OK 参数错误或未初始化。
 */
Std_ReturnType Fvm_SetFreshnessValue(uint16 pduId, uint32 value);

/**
 * @brief  读取单调计数器。
 * @param  pduId   新鲜度 PDU 标识。
 * @param  counter 输出计数器值。
 * @return E_OK 成功；E_NOT_OK 参数错误或未初始化。
 */
Std_ReturnType Fvm_GetFreshnessCounter(uint16 pduId, uint32 *counter);

/**
 * @brief  推进本端新鲜度计数器（发送成功后调用），并请求持久化。
 * @param  pduId 新鲜度 PDU 标识。
 * @return E_OK 成功；E_NOT_OK 参数错误或未初始化。
 */
Std_ReturnType Fvm_SyncFreshnessValue(uint16 pduId);

/**
 * @brief  抗重放检查：判断接收值是否落在窗口内且未重复。
 *
 * 每个 PDU 的首个接收帧用于建立窗口基线（对端起始值未知），此后
 * 窗口外或重复的旧值都会被拒绝。
 *
 * @param  pduId  新鲜度 PDU 标识。
 * @param  value  接收到的新鲜度值。
 * @param  result 输出 FVM_CHECK_* 结果。
 * @return E_OK 可接受（FVM_CHECK_FRESH）；E_NOT_OK 拒绝。
 */
Std_ReturnType Fvm_CheckFreshnessValue(uint16 pduId, uint32 value,
                                       Fvm_CheckResultType *result);

/**
 * @brief  读取模块版本信息。
 * @param  versioninfo 输出缓冲，空指针时上报 Det。
 */
void Fvm_GetVersionInfo(Std_VersionInfoType *versioninfo);

/*==============================================================================
 * 扩展接口（规范对齐的新鲜度管理 API）
 *============================================================================*/

/** @brief 原子获取当前新鲜度值并递增计数器（发送侧）。 */
Std_ReturnType Fvm_GetAndIncrement(uint32 fvmId, uint32 *pValue);

/** @brief 读取接收侧本地已接受的新鲜度值。 */
uint32 Fvm_GetLocalValue(uint32 fvmId);

/** @brief 更新接收侧本地已接受的新鲜度值。 */
void Fvm_UpdateLocalValue(uint32 fvmId, uint32 newValue);

/** @brief 抗重放检查：TRUE 表示值可接受并已更新窗口。 */
boolean Fvm_CheckFreshness(uint32 fvmId, uint32 rxValue);

/** @brief 跨节点新鲜度同步（仅前向推进）。 */
void Fvm_SyncValue(uint32 fvmId, uint32 syncValue);

/** @brief 带最大前向差值的抗重放检查（供 SecOC 配置使用）。 */
Std_ReturnType Fvm_CheckFreshnessValueEx(uint16 pduId, uint32 value,
                                         uint32 maxGap,
                                         Fvm_CheckResultType *result);

/** @brief 配置单个计数器（长度/阈值/持久化步长）。 */
Std_ReturnType Fvm_SetConfig(uint32 fvmId, const Fvm_ConfigType *pConfig);

/** @brief 读取单个计数器配置。 */
Std_ReturnType Fvm_GetConfig(uint32 fvmId, Fvm_ConfigType *pConfig);

/** @brief 读取运行统计。 */
Std_ReturnType Fvm_GetStatistics(Fvm_StatisticsType *pStatistics);

/**
 * @brief  溢出/触发密钥更新弱钩子（目标板可覆盖）。
 */
void Fvm_Hal_TriggerKeyUpdate(uint32 fvmId);

#ifdef __cplusplus
}
#endif

#endif /* FVM_H */
