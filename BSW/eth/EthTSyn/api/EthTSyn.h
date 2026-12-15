/**
 * @file    EthTSyn.h
 * @brief   SmartCarOs 以太网时间同步（gPTP 风格 Time Synchronization）。
 *
 * 在以太网 PDU 0 上收发 Sync/Follow_Up 帧，从 80 位时间戳
 * （48 位秒 + 32 位纳秒）恢复全局时间，维护本地时钟到全局时间的偏移，
 * 并通过 StbM_UpdateTime 把测量结果交给同步时基管理。
 */

#ifndef ETHTSYN_H
#define ETHTSYN_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 时间域数量。 */
#define ETHTSYN_NUM_DOMAINS         ((uint8)1U)
/** @brief 同步时基 ID（对应 StbM）。 */
#define ETHTSYN_TIME_BASE_ID        ((uint8)0U)
/** @brief 时间同步所用 EthIf PDU。 */
#define ETHTSYN_SYNC_PDU_ID         ((PduIdType)0U)
/** @brief 以太网帧头长度。 */
#define ETHTSYN_HEADER_LENGTH       ((uint16)14U)
/** @brief 同步报文长度。 */
#define ETHTSYN_SYNC_LENGTH         ((uint16)20U)
/** @brief 作为主时钟时的同步发送周期（主函数周期数）。 */
#define ETHTSYN_SYNC_INTERVAL       ((uint16)100U)
/** @brief 同步超时（主函数周期数）。 */
#define ETHTSYN_TIMEOUT_CYCLES      ((uint16)300U)

/** @brief 时间值（秒 + 纳秒）。 */
typedef struct EthTSyn_TimeType_tag {
    uint32 Seconds;         /**< 秒。 */
    uint32 Nanoseconds;     /**< 纳秒（0..999999999）。 */
} EthTSyn_TimeType;

/** @brief gPTP 角色。 */
typedef uint8 EthTSyn_RoleType;
#define ETHTSYN_ROLE_MASTER         ((EthTSyn_RoleType)0U)
#define ETHTSYN_ROLE_SLAVE          ((EthTSyn_RoleType)1U)

/** @brief 时间同步统计。 */
typedef struct EthTSyn_StatisticsType_tag {
    uint32 RxFrames;
    uint32 RxDropped;
    uint32 TxFrames;
    uint32 SyncTimeouts;
} EthTSyn_StatisticsType;

/**
 * @brief  初始化时间同步模块并注册 EthIf 接收处理函数。
 */
void EthTSyn_Init(void);

/**
 * @brief  周期主函数：推进本地时钟、处理同步超时、主时钟侧发送 Sync。
 */
void EthTSyn_MainFunction(void);

/**
 * @brief  发送同步报文。
 * @param  TxPduId     必须为 0。
 * @param  PduInfoPtr  为 NULL 时用当前时间组帧；长度为 ETHTSYN_SYNC_LENGTH
 *                     时直接发送给定载荷。
 * @return E_OK 表示已交给 EthIf。
 */
Std_ReturnType EthTSyn_Transmit(PduIdType TxPduId,
                                const PduInfoType *PduInfoPtr);

/**
 * @brief  接收同步报文。
 * @param  RxPduId     必须为 0。
 * @param  PduInfoPtr  完整以太网帧；也接受直接投递的 20 字节同步载荷。
 */
void EthTSyn_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);

/**
 * @brief  读取当前全局时间。
 * @param  seconds      输出秒。
 * @param  nanoseconds  输出纳秒。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType EthTSyn_GetTime(uint32 *seconds, uint32 *nanoseconds);

/**
 * @brief  查询是否已与主时钟同步。
 * @return TRUE 表示已同步。
 */
boolean EthTSyn_IsSynchronized(void);

/**
 * @brief  设置 gPTP 角色（Master/Slave）。
 */
Std_ReturnType EthTSyn_SetRole(EthTSyn_RoleType role);

/**
 * @brief  读取 gPTP 角色。
 */
Std_ReturnType EthTSyn_GetRole(EthTSyn_RoleType *role);

/**
 * @brief  读取统计信息。
 */
Std_ReturnType EthTSyn_GetStatistics(EthTSyn_StatisticsType *stats);

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void EthTSyn_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* ETHTSYN_H */
