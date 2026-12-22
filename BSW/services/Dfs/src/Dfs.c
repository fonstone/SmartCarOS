/**
 * @file    Dfs.c
 * @brief   SmartCarOs Dfs implementation: generic IO, DFX counters and
 *          static file layer with directory/permission support.
 */

#include "Dfs.h"
#include "Det.h"

typedef struct Dfs_FileType_tag {
    char   name[DFS_MAX_NAME_LEN];
    uint8  data[DFS_MAX_FILE_SIZE];
    uint16 size;
    uint8  permissions;
    boolean used;
} Dfs_FileType;

typedef struct Dfs_FileHandleType_tag {
    uint8  fileIndex;
    uint8  mode;
    uint16 offset;
    boolean used;
} Dfs_FileHandleType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static const uint32 *Dfs_DfxCounters[DFS_MAX_DFX_COUNTERS];
static Dfs_FileType Dfs_Files[DFS_MAX_FILES];
static Dfs_FileHandleType Dfs_Handles[DFS_MAX_FILES];
static boolean Dfs_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static uint16 Dfs_StrLen(const char *text)
{
    uint16 length = 0U;

    if (text == NULL_PTR) {
        return 0U;
    }
    while ((text[length] != '\0') && (length < DFS_MAX_NAME_LEN)) {
        ++length;
    }
    return length;
}

static boolean Dfs_StrEqual(const char *left, const char *right)
{
    uint16 i = 0U;

    if ((left == NULL_PTR) || (right == NULL_PTR)) {
        return FALSE;
    }
    while ((left[i] != '\0') && (right[i] != '\0') &&
           (i < DFS_MAX_NAME_LEN)) {
        if (left[i] != right[i]) {
            return FALSE;
        }
        ++i;
    }
    return (left[i] == right[i]) ? TRUE : FALSE;
}

static void Dfs_StrCopy(char *dst, const char *src)
{
    uint16 i = 0U;

    if ((dst == NULL_PTR) || (src == NULL_PTR)) {
        return;
    }
    while ((i < (uint16)(DFS_MAX_NAME_LEN - 1U)) && (src[i] != '\0')) {
        dst[i] = src[i];
        ++i;
    }
    dst[i] = '\0';
}

static uint8 Dfs_FindFile(const char *name)
{
    uint8 i;

    for (i = 0U; i < DFS_MAX_FILES; ++i) {
        if ((Dfs_Files[i].used == TRUE) &&
            (Dfs_StrEqual(Dfs_Files[i].name, name) == TRUE)) {
            return i;
        }
    }
    return (uint8)0xFFU;
}

static uint8 Dfs_FindFreeFile(void)
{
    uint8 i;

    for (i = 0U; i < DFS_MAX_FILES; ++i) {
        if (Dfs_Files[i].used == FALSE) {
            return i;
        }
    }
    return (uint8)0xFFU;
}

static boolean Dfs_ValidName(const char *name)
{
    uint16 length;

    if (name == NULL_PTR) {
        return FALSE;
    }
    length = Dfs_StrLen(name);
    return ((length > 0U) && (length < (uint16)DFS_MAX_NAME_LEN)) ? TRUE
                                                                   : FALSE;
}

static void Dfs_CopyInfo(const Dfs_FileType *file, Dfs_FileInfoType *info)
{
    Dfs_StrCopy(info->Name, file->name);
    info->Size = file->size;
    info->Permissions = file->permissions;
    info->Used = file->used;
}

void Dfs_Init(void)
{
    uint16 i;

    Dfs_Format();
    for (i = 0U; i < DFS_MAX_DFX_COUNTERS; ++i) {
        Dfs_DfxCounters[i] = NULL_PTR;
    }
    Dfs_Initialized = TRUE;
}

void Dfs_Format(void)
{
    uint8 i;

    for (i = 0U; i < DFS_MAX_FILES; ++i) {
        Dfs_Files[i].name[0] = '\0';
        Dfs_Files[i].size = 0U;
        Dfs_Files[i].permissions = 0U;
        Dfs_Files[i].used = FALSE;
        Dfs_Handles[i].fileIndex = 0U;
        Dfs_Handles[i].mode = 0U;
        Dfs_Handles[i].offset = 0U;
        Dfs_Handles[i].used = FALSE;
    }
}

Std_ReturnType Dfs_CreateFile(const char *name, uint8 permissions)
{
    uint8 index;

    if ((Dfs_Initialized == FALSE) || (Dfs_ValidName(name) == FALSE) ||
        (permissions == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (Dfs_FindFile(name) != (uint8)0xFFU) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_SET_MODE,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    index = Dfs_FindFreeFile();
    if (index == (uint8)0xFFU) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_SET_MODE, BSW_E_INTERNAL);
        return E_NOT_OK;
    }
    Dfs_Files[index].name[0] = '\0';
    Dfs_StrCopy(Dfs_Files[index].name, name);
    Dfs_Files[index].size = 0U;
    Dfs_Files[index].permissions = permissions;
    Dfs_Files[index].used = TRUE;
    return E_OK;
}

Std_ReturnType Dfs_DeleteFile(const char *name)
{
    uint8 index;
    uint8 i;

    if (Dfs_Initialized == FALSE) {
        return E_NOT_OK;
    }
    index = Dfs_FindFile(name);
    if (index == (uint8)0xFFU) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Dfs_Files[index].name[0] = '\0';
    Dfs_Files[index].size = 0U;
    Dfs_Files[index].permissions = 0U;
    Dfs_Files[index].used = FALSE;
    for (i = 0U; i < DFS_MAX_FILES; ++i) {
        if ((Dfs_Handles[i].used == TRUE) &&
            (Dfs_Handles[i].fileIndex == index)) {
            Dfs_Handles[i].used = FALSE;
        }
    }
    return E_OK;
}

Std_ReturnType Dfs_OpenFile(const char *name, uint8 mode, uint16 *pHandle)
{
    uint8 fileIndex;
    uint8 handleIndex;
    uint8 i;

    if ((Dfs_Initialized == FALSE) || (pHandle == NULL_PTR) ||
        (Dfs_ValidName(name) == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    fileIndex = Dfs_FindFile(name);
    if (fileIndex == (uint8)0xFFU) {
        if ((mode & DFS_OPEN_CREATE) == 0U) {
            return E_NOT_OK;
        }
        if (Dfs_CreateFile(name, (uint8)(DFS_PERM_READ | DFS_PERM_WRITE)) !=
            E_OK) {
            return E_NOT_OK;
        }
        fileIndex = Dfs_FindFile(name);
    }
    if ((mode & DFS_OPEN_READ) != 0U) {
        if ((Dfs_Files[fileIndex].permissions & DFS_PERM_READ) == 0U) {
            return E_NOT_OK;
        }
    }
    if (((mode & DFS_OPEN_WRITE) != 0U) ||
        ((mode & DFS_OPEN_APPEND) != 0U) ||
        ((mode & DFS_OPEN_TRUNCATE) != 0U)) {
        if ((Dfs_Files[fileIndex].permissions & DFS_PERM_WRITE) == 0U) {
            return E_NOT_OK;
        }
    }
    handleIndex = (uint8)0xFFU;
    for (i = 0U; i < DFS_MAX_FILES; ++i) {
        if (Dfs_Handles[i].used == FALSE) {
            handleIndex = i;
            break;
        }
    }
    if (handleIndex == (uint8)0xFFU) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_RECEIVE, BSW_E_INTERNAL);
        return E_NOT_OK;
    }
    if ((mode & DFS_OPEN_TRUNCATE) != 0U) {
        Dfs_Files[fileIndex].size = 0U;
    }
    Dfs_Handles[handleIndex].fileIndex = fileIndex;
    Dfs_Handles[handleIndex].mode = mode;
    Dfs_Handles[handleIndex].offset =
        ((mode & DFS_OPEN_APPEND) != 0U) ? Dfs_Files[fileIndex].size : 0U;
    Dfs_Handles[handleIndex].used = TRUE;
    *pHandle = (uint16)handleIndex;
    return E_OK;
}

Std_ReturnType Dfs_CloseFile(uint16 handle)
{
    if ((Dfs_Initialized == FALSE) || (handle >= (uint16)DFS_MAX_FILES) ||
        (Dfs_Handles[handle].used == FALSE)) {
        return E_NOT_OK;
    }
    Dfs_Handles[handle].used = FALSE;
    Dfs_Handles[handle].offset = 0U;
    return E_OK;
}

Std_ReturnType Dfs_ReadFile(uint16 handle, uint8 *buffer, uint16 length,
                            uint16 *readLength)
{
    Dfs_FileHandleType *h;
    Dfs_FileType *file;
    uint16 available;
    uint16 copyLength;
    uint16 i;

    if ((Dfs_Initialized == FALSE) || (handle >= (uint16)DFS_MAX_FILES) ||
        (buffer == NULL_PTR) || (readLength == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    h = &Dfs_Handles[handle];
    if ((h->used == FALSE) || ((h->mode & DFS_OPEN_READ) == 0U)) {
        return E_NOT_OK;
    }
    file = &Dfs_Files[h->fileIndex];
    if ((file->permissions & DFS_PERM_READ) == 0U) {
        return E_NOT_OK;
    }
    if (h->offset >= file->size) {
        *readLength = 0U;
        return E_OK;
    }
    available = (uint16)(file->size - h->offset);
    copyLength = (length < available) ? length : available;
    for (i = 0U; i < copyLength; ++i) {
        buffer[i] = file->data[h->offset + i];
    }
    h->offset = (uint16)(h->offset + copyLength);
    *readLength = copyLength;
    return E_OK;
}

Std_ReturnType Dfs_WriteFile(uint16 handle, const uint8 *data, uint16 length)
{
    Dfs_FileHandleType *h;
    Dfs_FileType *file;
    uint16 i;

    if ((Dfs_Initialized == FALSE) || (handle >= (uint16)DFS_MAX_FILES) ||
        (data == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    h = &Dfs_Handles[handle];
    if ((h->used == FALSE) ||
        (((h->mode & DFS_OPEN_WRITE) == 0U) &&
         ((h->mode & DFS_OPEN_APPEND) == 0U))) {
        return E_NOT_OK;
    }
    file = &Dfs_Files[h->fileIndex];
    if ((file->permissions & DFS_PERM_WRITE) == 0U) {
        return E_NOT_OK;
    }
    if (((uint32)h->offset + (uint32)length) > (uint32)DFS_MAX_FILE_SIZE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        file->data[h->offset + i] = data[i];
    }
    h->offset = (uint16)(h->offset + length);
    if (h->offset > file->size) {
        file->size = h->offset;
    }
    return E_OK;
}

Std_ReturnType Dfs_SeekFile(uint16 handle, uint16 offset)
{
    Dfs_FileHandleType *h;
    Dfs_FileType *file;

    if ((Dfs_Initialized == FALSE) || (handle >= (uint16)DFS_MAX_FILES) ||
        (Dfs_Handles[handle].used == FALSE)) {
        return E_NOT_OK;
    }
    h = &Dfs_Handles[handle];
    file = &Dfs_Files[h->fileIndex];
    if (offset > file->size) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    h->offset = offset;
    return E_OK;
}

Std_ReturnType Dfs_RewindFile(uint16 handle)
{
    return Dfs_SeekFile(handle, 0U);
}

Std_ReturnType Dfs_GetFileSize(const char *name, uint16 *length)
{
    uint8 index;

    if ((length == NULL_PTR) || (Dfs_Initialized == FALSE)) {
        return E_NOT_OK;
    }
    index = Dfs_FindFile(name);
    if (index == (uint8)0xFFU) {
        return E_NOT_OK;
    }
    *length = Dfs_Files[index].size;
    return E_OK;
}

Std_ReturnType Dfs_GetFileInfo(const char *name, Dfs_FileInfoType *info)
{
    uint8 index;

    if ((info == NULL_PTR) || (Dfs_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    index = Dfs_FindFile(name);
    if (index == (uint8)0xFFU) {
        return E_NOT_OK;
    }
    Dfs_CopyInfo(&Dfs_Files[index], info);
    return E_OK;
}

Std_ReturnType Dfs_ListFiles(Dfs_FileInfoType *list, uint8 maxEntries,
                             uint8 *count)
{
    uint8 i;
    uint8 written = 0U;

    if ((count == NULL_PTR) || (Dfs_Initialized == FALSE) ||
        ((list == NULL_PTR) && (maxEntries > 0U))) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; (i < DFS_MAX_FILES) && (written < maxEntries); ++i) {
        if (Dfs_Files[i].used == TRUE) {
            Dfs_CopyInfo(&Dfs_Files[i], &list[written]);
            ++written;
        }
    }
    *count = written;
    return E_OK;
}

Std_ReturnType Dfs_SetFilePermissions(const char *name, uint8 permissions)
{
    uint8 index;

    if ((Dfs_Initialized == FALSE) || (permissions == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    index = Dfs_FindFile(name);
    if (index == (uint8)0xFFU) {
        return E_NOT_OK;
    }
    Dfs_Files[index].permissions = permissions;
    return E_OK;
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
        BSW_DET_REPORT(BSW_MODULE_ID_DFS, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_DFS;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
