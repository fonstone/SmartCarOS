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
#define DFS_MAX_FILES           ((uint8)8U)
#define DFS_MAX_FILE_SIZE       ((uint16)128U)
#define DFS_MAX_NAME_LEN        ((uint8)16U)
#define DFS_INVALID_FILE_HANDLE ((uint16)0xFFFFU)

#define DFS_PERM_READ           ((uint8)0x01U)
#define DFS_PERM_WRITE          ((uint8)0x02U)
#define DFS_OPEN_READ           ((uint8)0x01U)
#define DFS_OPEN_WRITE          ((uint8)0x02U)
#define DFS_OPEN_APPEND         ((uint8)0x04U)
#define DFS_OPEN_CREATE         ((uint8)0x08U)
#define DFS_OPEN_TRUNCATE       ((uint8)0x10U)

/** @brief 文件信息。 */
typedef struct Dfs_FileInfoType_tag {
    char   Name[DFS_MAX_NAME_LEN];
    uint16 Size;
    uint8  Permissions;
    boolean Used;
} Dfs_FileInfoType;

/** @brief 初始化及格式化。 */
void Dfs_Init(void);
void Dfs_Format(void);

/** @brief 静态文件层接口。 */
Std_ReturnType Dfs_CreateFile(const char *name, uint8 permissions);
Std_ReturnType Dfs_DeleteFile(const char *name);
Std_ReturnType Dfs_OpenFile(const char *name, uint8 mode, uint16 *pHandle);
Std_ReturnType Dfs_CloseFile(uint16 handle);
Std_ReturnType Dfs_ReadFile(uint16 handle, uint8 *buffer, uint16 length,
                            uint16 *readLength);
Std_ReturnType Dfs_WriteFile(uint16 handle, const uint8 *data, uint16 length);
Std_ReturnType Dfs_SeekFile(uint16 handle, uint16 offset);
Std_ReturnType Dfs_RewindFile(uint16 handle);
Std_ReturnType Dfs_GetFileSize(const char *name, uint16 *length);
Std_ReturnType Dfs_GetFileInfo(const char *name, Dfs_FileInfoType *info);
Std_ReturnType Dfs_ListFiles(Dfs_FileInfoType *list, uint8 maxEntries,
                             uint8 *count);
Std_ReturnType Dfs_SetFilePermissions(const char *name, uint8 permissions);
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
