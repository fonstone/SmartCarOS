/**
 * @file    Dds.h
 * @brief   SmartCarOs 最小发布/订阅（Data Distribution Service）。
 *
 * 8 个主题、8 个订阅者；Publish 写入主题影子缓冲并置位，
 * 主函数把样本分发给所有订阅该主题的回调。
 */

#ifndef DDS_H
#define DDS_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 主题数量。 */
#define DDS_MAX_TOPICS              ((uint8)8U)
/** @brief 订阅者数量。 */
#define DDS_MAX_SUBSCRIBERS         ((uint8)8U)
/** @brief 单样本最大长度。 */
#define DDS_MAX_SAMPLE_SIZE         ((uint16)64U)

/** @brief 订阅回调原型。 */
typedef void (*Dds_CallbackType)(const uint8 *data, uint16 len);

/**
 * @brief  初始化发布/订阅模块。
 */
void Dds_Init(void);

/**
 * @brief  周期主函数：把待分发样本交给订阅者。
 */
void Dds_MainFunction(void);

/**
 * @brief  发布一个样本。
 * @param  topicId 主题号（0..DDS_MAX_TOPICS-1）。
 * @param  data    样本数据（len 为 0 时可为 NULL）。
 * @param  len     样本长度（0..DDS_MAX_SAMPLE_SIZE）。
 * @return E_OK 表示样本已缓存待分发。
 */
Std_ReturnType Dds_Publish(uint16 topicId, const uint8 *data, uint16 len);

/**
 * @brief  订阅主题。
 * @param  topicId  主题号。
 * @param  callback 收到样本时调用的回调。
 * @return E_OK 表示订阅成功。
 */
Std_ReturnType Dds_Subscribe(uint16 topicId, void (*callback)(const uint8 *, uint16));

/**
 * @brief  取消订阅。
 * @param  topicId  主题号。
 * @param  callback 订阅时登记的回调。
 * @return E_OK 表示已取消。
 */
Std_ReturnType Dds_Unsubscribe(uint16 topicId, void (*callback)(const uint8 *, uint16));

/**
 * @brief  读取版本信息。
 * @param  versioninfo 输出缓冲。
 */
void Dds_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* DDS_H */
