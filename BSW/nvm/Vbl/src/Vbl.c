/**
 * @file    Vbl.c
 * @brief   Vbl 实现：应用头、页对齐 OTA 写入、运行 CRC32 与启动校验。
 */

#include "Vbl.h"
#include "Det.h"

#include <string.h>

/** @brief 头部魔数偏移。 */
#define VBL_HDR_OFF_MAGIC       ((uint32)0U)
/** @brief 镜像长度偏移。 */
#define VBL_HDR_OFF_LENGTH      ((uint32)4U)
/** @brief 镜像 CRC32 偏移。 */
#define VBL_HDR_OFF_CRC         ((uint32)8U)
/** @brief 有效标志偏移。 */
#define VBL_HDR_OFF_FLAG        ((uint32)12U)
/** @brief 头部版本偏移。 */
#define VBL_HDR_OFF_VERSION     ((uint32)13U)
/** @brief 升级计数器偏移。 */
#define VBL_HDR_OFF_COUNTER     ((uint32)16U)
/** @brief 头部 CRC8 偏移。 */
#define VBL_HDR_OFF_CRC8        ((uint32)20U)
/** @brief 头部 CRC8 覆盖长度。 */
#define VBL_HDR_CRC8_LENGTH     ((uint32)20U)

#if defined(__GNUC__)
#define VBL_WEAK                __attribute__((weak))
#else
#define VBL_WEAK
#endif

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/** @brief 模拟应用 Flash。 */
static uint8 Vbl_Flash[VBL_FLASH_SIZE];
/** @brief 是否已初始化。 */
static boolean Vbl_Initialized;
/** @brief 首次初始化是否已完成上电擦除建模。 */
static boolean Vbl_PowerOnDone;

/** @brief 头部页工作缓冲。 */
static uint8 Vbl_HeaderPage[VBL_PAGE_SIZE];
/** @brief 页工作缓冲。 */
static uint8 Vbl_PageBuffer[VBL_PAGE_SIZE];

/** @brief OTA 会话是否有效。 */
static boolean Vbl_UpdateActive;
/** @brief 是否已写完并等待校验。 */
static boolean Vbl_UpdatePending;
/** @brief 本次升级镜像长度。 */
static uint32 Vbl_ImageLength;
/** @brief 本次升级期望 CRC32。 */
static uint32 Vbl_ExpectedCrc;
/** @brief 运行 CRC32（未取反）。 */
static uint32 Vbl_RunningCrc;
/** @brief 已写入字节数。 */
static uint32 Vbl_Written;
/** @brief 顺序写入游标。 */
static uint32 Vbl_Cursor;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  小端写入 32 位整数。
 */
static void Vbl_PutU32(uint8 *Dst, uint32 Value)
{
    Dst[0] = (uint8)(Value & 0xFFU);
    Dst[1] = (uint8)((Value >> 8) & 0xFFU);
    Dst[2] = (uint8)((Value >> 16) & 0xFFU);
    Dst[3] = (uint8)((Value >> 24) & 0xFFU);
}

/**
 * @brief  小端读取 32 位整数。
 */
static uint32 Vbl_GetU32(const uint8 *Src)
{
    return ((uint32)Src[0]) |
           ((uint32)Src[1] << 8) |
           ((uint32)Src[2] << 16) |
           ((uint32)Src[3] << 24);
}

/**
 * @brief  CRC8：多项式 0x2F，初值 0xFF，结果异或 0xFF。
 */
static uint8 Vbl_Crc8(const uint8 *Data, uint32 Length)
{
    uint8 crc = 0xFFU;
    uint32 i;
    uint8 bit;

    for (i = 0U; i < Length; ++i) {
        crc = (uint8)(crc ^ Data[i]);
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x80U) != 0U) {
                crc = (uint8)((uint8)(crc << 1) ^ 0x2FU);
            } else {
                crc = (uint8)(crc << 1);
            }
        }
    }
    return (uint8)(crc ^ 0xFFU);
}

/**
 * @brief  运行 CRC32 更新（多项式 0x04C11DB7，不取反）。
 */
static uint32 Vbl_Crc32Update(uint32 Crc, const uint8 *Data, uint32 Length)
{
    uint32 i;
    uint8 bit;

    for (i = 0U; i < Length; ++i) {
        Crc ^= ((uint32)Data[i] << 24);
        for (bit = 0U; bit < 8U; ++bit) {
            if ((Crc & 0x80000000U) != 0U) {
                Crc = (Crc << 1) ^ 0x04C11DB7U;
            } else {
                Crc = (Crc << 1);
            }
        }
    }
    return Crc;
}

/**
 * @brief  判断地址范围是否落在模拟 Flash 内。
 */
static boolean Vbl_IsRangeValid(uint32 Address, uint32 Length)
{
    if (Address >= VBL_FLASH_SIZE) {
        return FALSE;
    }
    if (Length > (VBL_FLASH_SIZE - Address)) {
        return FALSE;
    }
    return TRUE;
}

/**
 * @brief  判断地址与长度是否按页对齐。
 */
static boolean Vbl_IsPageAligned(uint32 Address, uint32 Length)
{
    if ((Address % VBL_PAGE_SIZE) != 0U) {
        return FALSE;
    }
    if ((Length == 0U) || ((Length % VBL_PAGE_SIZE) != 0U)) {
        return FALSE;
    }
    return TRUE;
}

/**
 * @brief  复位 OTA 会话状态。
 */
static void Vbl_ResetUpdate(void)
{
    Vbl_UpdateActive = FALSE;
    Vbl_UpdatePending = FALSE;
    Vbl_ImageLength = 0U;
    Vbl_ExpectedCrc = 0U;
    Vbl_RunningCrc = 0xFFFFFFFFU;
    Vbl_Written = 0U;
    Vbl_Cursor = VBL_IMAGE_START;
}

/**
 * @brief  读取并校验应用头。
 */
static boolean Vbl_ParseHeader(uint32 *Length, uint32 *Crc, boolean *Valid,
                               uint32 *Counter)
{
    uint32 length;

    if (Vbl_Hal_Read(VBL_APP_AREA_START, Vbl_HeaderPage, VBL_PAGE_SIZE) !=
        E_OK) {
        return FALSE;
    }
    if (Vbl_GetU32(&Vbl_HeaderPage[VBL_HDR_OFF_MAGIC]) != VBL_APP_MAGIC) {
        return FALSE;
    }
    if (Vbl_HeaderPage[VBL_HDR_OFF_VERSION] != VBL_HEADER_VERSION) {
        return FALSE;
    }
    if (Vbl_HeaderPage[VBL_HDR_OFF_CRC8] !=
        Vbl_Crc8(Vbl_HeaderPage, VBL_HDR_CRC8_LENGTH)) {
        return FALSE;
    }

    length = Vbl_GetU32(&Vbl_HeaderPage[VBL_HDR_OFF_LENGTH]);
    if ((length == 0U) || (length > VBL_IMAGE_CAPACITY) ||
        ((length % VBL_PAGE_SIZE) != 0U)) {
        return FALSE;
    }

    *Length = length;
    *Crc = Vbl_GetU32(&Vbl_HeaderPage[VBL_HDR_OFF_CRC]);
    *Valid = (Vbl_HeaderPage[VBL_HDR_OFF_FLAG] == VBL_VALID_FLAG) ? TRUE
                                                                 : FALSE;
    *Counter = Vbl_GetU32(&Vbl_HeaderPage[VBL_HDR_OFF_COUNTER]);
    return TRUE;
}

/**
 * @brief  在头部页缓冲中构造应用头。
 */
static void Vbl_BuildHeaderPage(uint32 Length, uint32 Crc, boolean Valid,
                                uint32 Counter)
{
    (void)memset(Vbl_HeaderPage, 0xFF, (size_t)VBL_PAGE_SIZE);
    Vbl_PutU32(&Vbl_HeaderPage[VBL_HDR_OFF_MAGIC], VBL_APP_MAGIC);
    Vbl_PutU32(&Vbl_HeaderPage[VBL_HDR_OFF_LENGTH], Length);
    Vbl_PutU32(&Vbl_HeaderPage[VBL_HDR_OFF_CRC], Crc);
    Vbl_HeaderPage[VBL_HDR_OFF_FLAG] =
        (Valid != FALSE) ? VBL_VALID_FLAG : VBL_INVALID_FLAG;
    Vbl_HeaderPage[VBL_HDR_OFF_VERSION] = VBL_HEADER_VERSION;
    Vbl_PutU32(&Vbl_HeaderPage[VBL_HDR_OFF_COUNTER], Counter);
    Vbl_HeaderPage[VBL_HDR_OFF_CRC8] =
        Vbl_Crc8(Vbl_HeaderPage, VBL_HDR_CRC8_LENGTH);
}

/**
 * @brief  擦除并重写应用头页。
 */
static Std_ReturnType Vbl_StoreHeaderPage(void)
{
    if (Vbl_Hal_Erase(VBL_APP_AREA_START, VBL_PAGE_SIZE) != E_OK) {
        return E_NOT_OK;
    }
    return Vbl_Hal_Write(VBL_APP_AREA_START, Vbl_HeaderPage, VBL_PAGE_SIZE);
}

/**
 * @brief  按页读取并计算整镜像 CRC32。
 */
static Std_ReturnType Vbl_ComputeImageCrc(uint32 Length, uint32 *Crc)
{
    uint32 offset = 0U;
    uint32 chunk;
    uint32 running = 0xFFFFFFFFU;

    while (offset < Length) {
        chunk = Length - offset;
        if (chunk > VBL_PAGE_SIZE) {
            chunk = VBL_PAGE_SIZE;
        }
        if (Vbl_Hal_Read(VBL_IMAGE_START + offset, Vbl_PageBuffer, chunk) !=
            E_OK) {
            return E_NOT_OK;
        }
        running = Vbl_Crc32Update(running, Vbl_PageBuffer, chunk);
        offset += chunk;
    }
    *Crc = running ^ 0xFFFFFFFFU;
    return E_OK;
}

VBL_WEAK Std_ReturnType Vbl_Hal_Erase(uint32 Address, uint32 Length)
{
    if (!Vbl_IsPageAligned(Address, Length)) {
        return E_NOT_OK;
    }
    if (!Vbl_IsRangeValid(Address, Length)) {
        return E_NOT_OK;
    }
    (void)memset(&Vbl_Flash[Address], 0xFF, (size_t)Length);
    return E_OK;
}

VBL_WEAK Std_ReturnType Vbl_Hal_Write(uint32 Address, const uint8 *Data,
                                      uint32 Length)
{
    uint32 i;

    if (Data == NULL_PTR) {
        return E_NOT_OK;
    }
    if (!Vbl_IsPageAligned(Address, Length)) {
        return E_NOT_OK;
    }
    if (!Vbl_IsRangeValid(Address, Length)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < Length; ++i) {
        if ((Vbl_Flash[Address + i] & Data[i]) != Data[i]) {
            return E_NOT_OK;
        }
    }
    for (i = 0U; i < Length; ++i) {
        Vbl_Flash[Address + i] = (uint8)(Vbl_Flash[Address + i] & Data[i]);
    }
    return E_OK;
}

VBL_WEAK Std_ReturnType Vbl_Hal_Read(uint32 Address, uint8 *Data,
                                     uint32 Length)
{
    if (Data == NULL_PTR) {
        return E_NOT_OK;
    }
    if (!Vbl_IsRangeValid(Address, Length)) {
        return E_NOT_OK;
    }
    (void)memcpy(Data, &Vbl_Flash[Address], (size_t)Length);
    return E_OK;
}

void Vbl_Init(void)
{
    if (Vbl_PowerOnDone == FALSE) {
        (void)memset(Vbl_Flash, 0xFF, (size_t)VBL_FLASH_SIZE);
        Vbl_PowerOnDone = TRUE;
    }
    Vbl_ResetUpdate();
    Vbl_Initialized = TRUE;
}

boolean Vbl_CheckAppValid(void)
{
    uint32 length = 0U;
    uint32 crc = 0U;
    uint32 counter = 0U;
    uint32 actual = 0U;
    boolean valid = FALSE;

    if (Vbl_Initialized == FALSE) {
        return FALSE;
    }
    if (Vbl_ParseHeader(&length, &crc, &valid, &counter) == FALSE) {
        return FALSE;
    }
    if (valid == FALSE) {
        return FALSE;
    }
    if (Vbl_ComputeImageCrc(length, &actual) != E_OK) {
        return FALSE;
    }
    return (actual == crc) ? TRUE : FALSE;
}

Std_ReturnType Vbl_WriteAppValidFlag(boolean Valid)
{
    uint32 length = 0U;
    uint32 crc = 0U;
    uint32 counter = 0U;
    uint32 actual = 0U;
    boolean storedValid = FALSE;

    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    if (Valid == FALSE) {
        if (Vbl_ParseHeader(&length, &crc, &storedValid, &counter) != FALSE) {
            Vbl_BuildHeaderPage(length, crc, FALSE, counter);
            return Vbl_StoreHeaderPage();
        }
        /* 头部不可解析时直接擦除头页，保证应用不可启动。 */
        (void)Vbl_Hal_Erase(VBL_APP_AREA_START, VBL_PAGE_SIZE);
        return E_OK;
    }

    if (Vbl_ParseHeader(&length, &crc, &storedValid, &counter) == FALSE) {
        return E_NOT_OK;
    }
    if (Vbl_ComputeImageCrc(length, &actual) != E_OK) {
        return E_NOT_OK;
    }
    if (actual != crc) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE, BSW_E_INTERNAL);
        return E_NOT_OK;
    }
    Vbl_BuildHeaderPage(length, crc, TRUE, counter);
    return Vbl_StoreHeaderPage();
}

Std_ReturnType Vbl_StartUpdate(uint32 ImageLength, uint32 ImageCrc32)
{
    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_INIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((ImageLength == 0U) || (ImageLength > VBL_IMAGE_CAPACITY) ||
        ((ImageLength % VBL_PAGE_SIZE) != 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_INIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    Vbl_ResetUpdate();
    Vbl_ImageLength = ImageLength;
    Vbl_ExpectedCrc = ImageCrc32;
    Vbl_UpdateActive = TRUE;
    return E_OK;
}

Std_ReturnType Vbl_MemoryMemDataErase(uint32 Address, uint32 Length)
{
    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (!Vbl_IsPageAligned(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (!Vbl_IsRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (Vbl_Hal_Erase(Address, Length) != E_OK) {
        return E_NOT_OK;
    }

    /* 擦除后旧会话失效，OTA 需重新调用 Vbl_StartUpdate。 */
    Vbl_ResetUpdate();
    return E_OK;
}

Std_ReturnType Vbl_MemoryMemDataWrite(uint32 Address, const uint8 *Data,
                                      uint32 Length)
{
    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (!Vbl_IsPageAligned(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if ((Address < VBL_IMAGE_START) || (!Vbl_IsRangeValid(Address, Length))) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_TRANSMIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (Vbl_UpdateActive == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_TRANSMIT, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (Address != Vbl_Cursor) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_TRANSMIT, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if ((Vbl_Written + Length) > Vbl_ImageLength) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Vbl_Hal_Write(Address, Data, Length) != E_OK) {
        return E_NOT_OK;
    }

    Vbl_RunningCrc = Vbl_Crc32Update(Vbl_RunningCrc, Data, Length);
    Vbl_Written += Length;
    Vbl_Cursor += Length;
    if (Vbl_Written == Vbl_ImageLength) {
        Vbl_UpdatePending = TRUE;
    }
    return E_OK;
}

Std_ReturnType Vbl_MemoryMemDataRead(uint32 Address, uint8 *Data,
                                     uint32 Length)
{
    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_RECEIVE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (!Vbl_IsRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_RECEIVE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return Vbl_Hal_Read(Address, Data, Length);
}

Std_ReturnType Vbl_MainFunction(void)
{
    uint32 actual;
    uint32 length = 0U;
    uint32 crc = 0U;
    uint32 counter = 0U;
    boolean valid = FALSE;

    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_MAIN_FUNCTION,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Vbl_UpdatePending == FALSE) {
        return E_OK;
    }

    actual = Vbl_RunningCrc ^ 0xFFFFFFFFU;
    if ((Vbl_Written != Vbl_ImageLength) || (actual != Vbl_ExpectedCrc)) {
        /* 校验失败：擦除头页，旧应用不再有效。 */
        (void)Vbl_Hal_Erase(VBL_APP_AREA_START, VBL_PAGE_SIZE);
        Vbl_ResetUpdate();
        return E_NOT_OK;
    }

    if (Vbl_ParseHeader(&length, &crc, &valid, &counter) == FALSE) {
        counter = 0U;
    }
    Vbl_BuildHeaderPage(Vbl_ImageLength, actual, TRUE, counter + 1U);
    if (Vbl_StoreHeaderPage() != E_OK) {
        Vbl_ResetUpdate();
        return E_NOT_OK;
    }

    Vbl_ResetUpdate();
    return E_OK;
}

void Vbl_GetVersionInfo(Std_VersionInfoType *VersionInfo)
{
    if (VersionInfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    VersionInfo->vendorID = SMARTCAROS_VENDOR_ID;
    VersionInfo->moduleID = BSW_MODULE_ID_VBL;
    VersionInfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    VersionInfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    VersionInfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
