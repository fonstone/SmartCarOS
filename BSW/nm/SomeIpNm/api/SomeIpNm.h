/**
 * @file    SomeIpNm.h
 * @brief   SmartCarOs SOME/IP 服务级网络管理（Service-level NM）。
 *
 * 根据 SOME/IP-SD 远端服务可用性唤醒/释放对应 ComM 通道，并支持用户网络请求。
 */

#ifndef SOMEIPNM_H
#define SOMEIPNM_H

#include "Std_Types.h"
#include "ComM.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SOMEIPNM_MAX_SERVICES       ((uint8)8U)
#define SOMEIPNM_NUM_CHANNELS       COMM_NUM_CHANNELS

/** @brief 统计信息。 */
typedef struct SomeIpNm_StatisticsType_tag {
    uint32 WakeCount;
    uint32 SleepCount;
    uint32 ServiceOnline;
    uint32 ServiceOffline;
} SomeIpNm_StatisticsType;

/** @brief 初始化 SOME/IP NM。 */
Std_ReturnType SomeIpNm_Init(void);
/** @brief 周期主函数：轮询服务可用性并联动 ComM 通道。 */
void SomeIpNm_MainFunction(void);
/** @brief 注册服务 → ComM 通道映射（默认实例 1）。 */
Std_ReturnType SomeIpNm_RegisterService(uint16 serviceId, uint8 channel);
/** @brief 注册服务/实例 → ComM 通道映射。 */
Std_ReturnType SomeIpNm_RegisterServiceInstance(uint16 serviceId,
                                                uint16 instanceId,
                                                uint8 channel);
/** @brief 请求/释放本地网络。 */
Std_ReturnType SomeIpNm_NetworkRequest(uint8 channel);
Std_ReturnType SomeIpNm_NetworkRelease(uint8 channel);
/** @brief 查询通道是否因服务或用户请求处于激活。 */
Std_ReturnType SomeIpNm_GetChannelActive(uint8 channel, boolean *active);
/** @brief 读取统计。 */
Std_ReturnType SomeIpNm_GetStatistics(SomeIpNm_StatisticsType *stats);
/** @brief 读取版本信息。 */
void SomeIpNm_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* SOMEIPNM_H */
