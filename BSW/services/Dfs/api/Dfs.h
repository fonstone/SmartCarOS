/**
 * @file    Dfs.h
 * @brief   SmartCarOs 通用数据流与 DFX 计数接口。
 *
 * 统一 I/O 协议：所有数据源（NvM/存储、总线、调试通道）以同一接口暴露，
 * 供上层按流读写；同时提供 DFX 计数的注册/读取三层范式。
 */

#ifndef DFS_H
#define DFS_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 数据流读函数。 */
typedef Std_ReturnType (*Dfs_ReadFnType)(void *context, uint8 *buffer,
                                         uint16 length, uint16 *readLength);
/** @brief 数据流写函数。 */
typedef Std_ReturnType (*Dfs_WriteFnType)(void *context, const uint8 *buffer,
                                          uint16 length);
/** @brief 数据流控制函数。 */
typedef Std_ReturnType (*Dfs_IoctlFnType)(void *context, uint16 command,
                                          void *argument);

/** @brief 统一 I/O 接口。 */
typedef struct Dfs_IoInterfaceType_tag {
    void             *context;
    Dfs_ReadFnType    read;
    Dfs_WriteFnType   write;
    Dfs_IoctlFnType   ioctl;
} Dfs_IoInterfaceType;

#define DFS_MAX_DFX_COUNTERS    ((uint16)16U)

/** @brief 初始化。 */
void Dfs_Init(void);
/** @brief 读取数据流。 */
Std_ReturnType Dfs_Read(const Dfs_IoInterfaceType *io, uint8 *buffer,
                        uint16 length, uint16 *readLength);
/** @brief 写入数据流。 */
Std_ReturnType Dfs_Write(const Dfs_IoInterfaceType *io, const uint8 *buffer,
                         uint16 length);
/** @brief 控制数据流。 */
Std_ReturnType Dfs_Ioctl(const Dfs_IoInterfaceType *io, uint16 command,
                         void *argument);

/** @brief 注册 DFX 计数指针。 */
Std_ReturnType Dfs_RegisterDfxCounter(uint16 counterId, const uint32 *counter);
/** @brief 读取 DFX 计数。 */
Std_ReturnType Dfs_ReadDfxCounter(uint16 counterId, uint32 *value);
/** @brief 读取版本信息。 */
void Dfs_GetVersionInfo(Std_VersionInfoType *versioninfo);

#ifdef __cplusplus
}
#endif

#endif /* DFS_H */
