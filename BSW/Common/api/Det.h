/**
 * @file    Det.h
 * @brief   SmartCarOs 开发错误上报（Default Error Tracer）。
 *
 * 所有 BSW 模块的错误统一经 Det_ReportError 上报；Det 维护
 * 最近错误环形缓冲与累计计数，供 DFX/Scm 读取。
 */

#ifndef DET_H
#define DET_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 单条开发错误记录。 */
typedef struct Det_ErrorEntryType_tag {
    uint16 ModuleId;
    uint8  InstanceId;
    uint8  ApiId;
    uint8  ErrorId;
    uint8  reserved;
    uint32 Count;
} Det_ErrorEntryType;

/** @brief 用户回调原型。 */
typedef void (*Det_CallbackType)(uint16 ModuleId, uint8 InstanceId,
                                 uint8 ApiId, uint8 ErrorId);

/**
 * @brief  初始化 Det。
 */
void Det_Init(void);

/**
 * @brief  启动 Det（初始化完成后允许上报）。
 */
void Det_Start(void);

/**
 * @brief  上报开发错误。
 * @return E_OK 表示已记录。
 */
Std_ReturnType Det_ReportError(uint16 ModuleId, uint8 InstanceId,
                               uint8 ApiId, uint8 ErrorId);

/**
 * @brief  上报运行时错误。
 */
Std_ReturnType Det_ReportRuntimeError(uint16 ModuleId, uint8 InstanceId,
                                      uint8 ApiId, uint8 ErrorId);

/**
 * @brief  上报瞬态故障。
 */
Std_ReturnType Det_ReportTransientFault(uint16 ModuleId, uint8 InstanceId,
                                        uint8 ApiId, uint8 ErrorId);

/**
 * @brief  注册用户回调（置 NULL_PTR 取消）。
 */
void Det_SetCallback(Det_CallbackType callback);

/**
 * @brief  读取累计错误次数。
 */
uint32 Det_GetErrorCount(void);

/**
 * @brief  读取最近一条错误。
 * @param  entry 输出缓冲。
 * @return TRUE 表示存在记录。
 */
boolean Det_GetLastError(Det_ErrorEntryType *entry);

/**
 * @brief  清空错误记录（调试用）。
 */
void Det_Clear(void);

#ifdef __cplusplus
}
#endif

#endif /* DET_H */
