/**
 * @file    Dfs.c
 * @brief   Dfs 实现：接口校验 + DFX 计数注册表。
 */

#include "Dfs.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static const uint32 *Dfs_DfxCounters[DFS_MAX_DFX_COUNTERS];
static boolean Dfs_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

void Dfs_Init(void)
{
    uint16 i;

    for (i = 0U; i < DFS_MAX_DFX_COUNTERS; ++i) {
        Dfs_DfxCounters[i] = NULL_PTR;
    }
    Dfs_Initialized = TRUE;
}

Std_ReturnType Dfs_Read(const Dfs_IoInterfaceType *io, uint8 *buffer,
                        uint16 length, uint16 *readLength)
{
    if ((io == NULL_PTR) || (io->read == NULL_PTR) || (buffer == NULL_PTR) ||
        (readLength == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    return io->read(io->context, buffer, length, readLength);
}

Std_ReturnType Dfs_Write(const Dfs_IoInterfaceType *io, const uint8 *buffer,
                         uint16 length)
{
    if ((io == NULL_PTR) || (io->write == NULL_PTR) || (buffer == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    return io->write(io->context, buffer, length);
}

Std_ReturnType Dfs_Ioctl(const Dfs_IoInterfaceType *io, uint16 command,
                         void *argument)
{
    if ((io == NULL_PTR) || (io->ioctl == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_SET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    return io->ioctl(io->context, command, argument);
}

Std_ReturnType Dfs_RegisterDfxCounter(uint16 counterId, const uint32 *counter)
{
    if ((counterId >= DFS_MAX_DFX_COUNTERS) || (counter == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Dfs_DfxCounters[counterId] = counter;
    return E_OK;
}

Std_ReturnType Dfs_ReadDfxCounter(uint16 counterId, uint32 *value)
{
    if ((counterId >= DFS_MAX_DFX_COUNTERS) || (value == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (Dfs_DfxCounters[counterId] == NULL_PTR) {
        return E_NOT_OK;
    }
    *value = *Dfs_DfxCounters[counterId];
    return E_OK;
}

void Dfs_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_DFS;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
