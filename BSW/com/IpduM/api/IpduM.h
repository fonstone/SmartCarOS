/**
 * @file    IpduM.h
 * @brief   SmartCarOs I-PDU 复用（IPDU Multiplexer）。
 */

#ifndef IPDUM_H
#define IPDUM_H

#include "Std_Types.h"
#include "ComStack_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 容器 PDU ID。 */
typedef uint16 IpduM_PduIdType;

#define IPDUM_MAX_CONTAINERS    ((IpduM_PduIdType)4U)
#define IPDUM_MAX_SUB_PDU       ((uint8)4U)
#define IPDUM_CONTAINER_SIZE    ((uint16)8U)

/** @brief 初始化。 */
Std_ReturnType IpduM_Init(void);
/** @brief 反初始化。 */
void IpduM_DeInit(void);

/** @brief 设置复用选择子。 */
Std_ReturnType IpduM_SetMuxSelector(IpduM_PduIdType containerId, uint8 selector);
/** @brief 读取复用选择子。 */
uint8 IpduM_GetMuxSelector(IpduM_PduIdType containerId);
/** @brief 写入容器数据。 */
Std_ReturnType IpduM_WriteContainer(IpduM_PduIdType containerId,
                                    const uint8 *data, uint8 length);
/** @brief 读取容器数据。 */
Std_ReturnType IpduM_ReadContainer(IpduM_PduIdType containerId,
                                   uint8 *data, uint8 *length);
/** @brief 配置一个子 PDU 槽位（选择子、偏移、长度）。 */
Std_ReturnType IpduM_RegisterSubPdu(IpduM_PduIdType containerId, uint8 slot,
                                    uint8 selector, uint8 offset, uint8 length);
/** @brief 写入指定子 PDU 数据。 */
Std_ReturnType IpduM_WriteSubPdu(IpduM_PduIdType containerId, uint8 slot,
                                 const uint8 *data, uint8 length);
/** @brief 读取指定子 PDU 数据。 */
Std_ReturnType IpduM_ReadSubPdu(IpduM_PduIdType containerId, uint8 slot,
                                uint8 *data, uint8 capacity, uint8 *length);
/** @brief 发送容器（打包选择子 + 载荷）。 */
Std_ReturnType IpduM_Transmit(IpduM_PduIdType containerId,
                              const PduInfoType *PduInfoPtr);
/** @brief 接收指示：解析选择子并保存载荷。 */
void IpduM_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 周期发送主函数。 */
void IpduM_MainFunctionTx(void);
/** @brief 读取版本信息。 */
void IpduM_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* IPDUM_H */
