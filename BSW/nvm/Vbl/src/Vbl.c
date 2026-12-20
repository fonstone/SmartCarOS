/**
 * @file    Vbl.c
 * @brief   Vbl 实现：A/B 双区应用头、页对齐 OTA、CRC/签名校验、防回滚与断点续传。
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
/** @brief 镜像签名偏移。 */
#define VBL_HDR_OFF_SIGNATURE   ((uint32)24U)

/** @brief 挂起元数据在头页内的偏移。 */
#define VBL_PEND_OFF             ((uint32)32U)
/** @brief 挂起元数据魔数。 */
#define VBL_PEND_MAGIC           ((uint32)0x50454E44UL) /* 'PEND' */
/** @brief 挂起元数据 CRC8 偏移（相对头页）。 */
#define VBL_PEND_OFF_CRC8        ((uint32)60U)
/** @brief 进度页位图偏移（相对头页）。 */
#define VBL_PROGRESS_OFF         ((uint32)64U)
/** @brief 进度位图字节数（最多 64 页）。 */
#define VBL_PROGRESS_BYTES       ((uint32)8U)
/** @brief 进度位图后的备用区偏移。 */
#define VBL_PROGRESS_RESERVED    ((uint32)72U)

/** @brief 默认签名密钥（目标项目可通过 Vbl_SetSignatureKey 覆盖）。 */
static const uint8 Vbl_DefaultKey[16] = {
    0x53U, 0x43U, 0x4FU, 0x53U, 0x2DU, 0x56U, 0x42U, 0x4CU,
    0x2DU, 0x4BU, 0x45U, 0x59U, 0x2DU, 0x30U, 0x31U, 0x00U
};

#if defined(__GNUC__)
#define VBL_WEAK                __attribute__((weak))
#else
#define VBL_WEAK
#endif

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/** @brief 模拟应用 Flash（A/B 双 bank）。 */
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
/** @brief 当前 OTA 目标 bank。 */
static uint8 Vbl_UpdateBank;
/** @brief 当前有效应用 bank。 */
static uint8 Vbl_ActiveBank;
/** @brief 本次升级镜像长度。 */
static uint32 Vbl_ImageLength;
/** @brief 本次升级期望 CRC32。 */
static uint32 Vbl_ExpectedCrc;
/** @brief 本次升级版本号。 */
static uint32 Vbl_UpdateVersion;
/** @brief 本次升级期望签名。 */
static uint8 Vbl_ExpectedSignature[VBL_SIGNATURE_SIZE];
/** @brief 本次升级是否要求签名校验。 */
static boolean Vbl_UpdateSigRequired;
/** @brief 运行 CRC32（未取反）。 */
static uint32 Vbl_RunningCrc;
/** @brief 已写入字节数。 */
static uint32 Vbl_Written;
/** @brief 顺序写入游标（bank 内逻辑地址）。 */
static uint32 Vbl_Cursor;
/** @brief 签名校验开关。 */
static boolean Vbl_SignatureRequired;
/** @brief 最小允许版本（防回滚）。 */
static uint32 Vbl_MinVersion;
/** @brief 已提交版本缓存。 */
static uint32 Vbl_CommittedVersion;
/** @brief 签名密钥。 */
static uint8 Vbl_SignatureKey[16];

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
 * @brief  FNV-1a 64 位更新，用于带密钥的 8 字节镜像签名。
 */
static uint64 Vbl_FnvUpdate(uint64 Hash, const uint8 *Data, uint32 Length)
{
    uint32 i;

    for (i = 0U; i < Length; ++i) {
        Hash ^= (uint64)Data[i];
        Hash *= (uint64)0x00000100000001B3ULL;
    }
    return Hash;
}

/**
 * @brief  判断物理地址范围是否落在模拟 Flash 内。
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
 * @brief  判断逻辑 bank 内范围是否合法。
 */
static boolean Vbl_IsBankRangeValid(uint32 Address, uint32 Length)
{
    if (Address >= VBL_BANK_SIZE) {
        return FALSE;
    }
    if (Length > (VBL_BANK_SIZE - Address)) {
        return FALSE;
    }
    return TRUE;
}

static uint32 Vbl_BankPhysical(uint8 Bank, uint32 Logical)
{
    return ((uint32)Bank * VBL_BANK_SIZE) + Logical;
}

static void Vbl_ResetUpdate(void)
{
    Vbl_UpdateActive = FALSE;
    Vbl_UpdatePending = FALSE;
    Vbl_UpdateBank = 0U;
    Vbl_ImageLength = 0U;
    Vbl_ExpectedCrc = 0U;
    Vbl_UpdateVersion = 0U;
    Vbl_UpdateSigRequired = FALSE;
    Vbl_RunningCrc = 0xFFFFFFFFU;
    Vbl_Written = 0U;
    Vbl_Cursor = VBL_IMAGE_START;
    (void)memset(Vbl_ExpectedSignature, 0, sizeof(Vbl_ExpectedSignature));
}

static void Vbl_InitDefaultKey(void)
{
    (void)memcpy(Vbl_SignatureKey, Vbl_DefaultKey, sizeof(Vbl_SignatureKey));
}

/**
 * @brief  读取并校验指定 bank 的应用头。
 */
static boolean Vbl_ParseHeaderAtBank(uint8 Bank, uint32 *Length, uint32 *Crc,
                                     boolean *Valid, uint32 *Counter)
{
    uint32 length;
    uint32 headerAddr = Vbl_BankPhysical(Bank, VBL_APP_AREA_START);

    if (Vbl_Hal_Read(headerAddr, Vbl_HeaderPage, VBL_PAGE_SIZE) != E_OK) {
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
 * @brief  在头部页缓冲中构造应用头（保留签名区域）。
 */
static void Vbl_BuildHeaderPage(uint32 Length, uint32 Crc, boolean Valid,
                                uint32 Counter, const uint8 *Signature)
{
    uint8 i;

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
    if (Signature != NULL_PTR) {
        for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
            Vbl_HeaderPage[VBL_HDR_OFF_SIGNATURE + i] = Signature[i];
        }
    }
}

/**
 * @brief  擦除并重写指定 bank 的头部页。
 */
static Std_ReturnType Vbl_StoreHeaderPageAtBank(uint8 Bank)
{
    uint32 address = Vbl_BankPhysical(Bank, VBL_APP_AREA_START);

    if (Vbl_Hal_Erase(address, VBL_PAGE_SIZE) != E_OK) {
        return E_NOT_OK;
    }
    return Vbl_Hal_Write(address, Vbl_HeaderPage, VBL_PAGE_SIZE);
}

/**
 * @brief  按页读取 bank 内镜像并计算 CRC32。
 */
static Std_ReturnType Vbl_ComputeBankCrc(uint8 Bank, uint32 Length,
                                         uint32 *Crc)
{
    uint32 offset = 0U;
    uint32 chunk;
    uint32 running = 0xFFFFFFFFU;
    uint32 logical;

    while (offset < Length) {
        chunk = Length - offset;
        if (chunk > VBL_PAGE_SIZE) {
            chunk = VBL_PAGE_SIZE;
        }
        logical = VBL_IMAGE_START + offset;
        if (Vbl_Hal_Read(Vbl_BankPhysical(Bank, logical), Vbl_PageBuffer,
                         chunk) != E_OK) {
            return E_NOT_OK;
        }
        running = Vbl_Crc32Update(running, Vbl_PageBuffer, chunk);
        offset += chunk;
    }
    *Crc = running ^ 0xFFFFFFFFU;
    return E_OK;
}

/**
 * @brief  按页读取 bank 内镜像并计算 8 字节密钥签名。
 */
static Std_ReturnType Vbl_ComputeBankSignature(uint8 Bank, uint32 Length,
                                               uint8 *Signature)
{
    uint64 hash = (uint64)0xCBF29CE484222325ULL;
    uint32 offset = 0U;
    uint32 chunk;
    uint8 i;

    hash = Vbl_FnvUpdate(hash, Vbl_SignatureKey,
                         (uint32)sizeof(Vbl_SignatureKey));
    while (offset < Length) {
        chunk = Length - offset;
        if (chunk > VBL_PAGE_SIZE) {
            chunk = VBL_PAGE_SIZE;
        }
        if (Vbl_Hal_Read(Vbl_BankPhysical(Bank, VBL_IMAGE_START + offset),
                         Vbl_PageBuffer, chunk) != E_OK) {
            return E_NOT_OK;
        }
        hash = Vbl_FnvUpdate(hash, Vbl_PageBuffer, chunk);
        offset += chunk;
    }
    hash = Vbl_FnvUpdate(hash, Vbl_SignatureKey,
                         (uint32)sizeof(Vbl_SignatureKey));
    for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
        Signature[i] = (uint8)((hash >> (8U * i)) & 0xFFU);
    }
    return E_OK;
}

/**
 * @brief  校验 bank 内应用是否完整有效（头、CRC、签名）。
 */
static boolean Vbl_IsBankImageValid(uint8 Bank, uint32 *Counter)
{
    uint32 length = 0U;
    uint32 crc = 0U;
    uint32 actual = 0U;
    uint32 counter = 0U;
    boolean valid = FALSE;
    uint8 signature[VBL_SIGNATURE_SIZE];
    uint8 i;

    if (Vbl_ParseHeaderAtBank(Bank, &length, &crc, &valid, &counter) == FALSE) {
        return FALSE;
    }
    if (valid == FALSE) {
        return FALSE;
    }
    if (Vbl_ComputeBankCrc(Bank, length, &actual) != E_OK) {
        return FALSE;
    }
    if (actual != crc) {
        return FALSE;
    }
    if (Vbl_SignatureRequired != FALSE) {
        uint8 computed[VBL_SIGNATURE_SIZE];

        for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
            signature[i] = Vbl_HeaderPage[VBL_HDR_OFF_SIGNATURE + i];
        }
        if (Vbl_ComputeBankSignature(Bank, length, computed) != E_OK) {
            return FALSE;
        }
        for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
            if (signature[i] != computed[i]) {
                return FALSE;
            }
        }
    }
    if (Counter != NULL_PTR) {
        *Counter = counter;
    }
    return TRUE;
}

/**
 * @brief  扫描 A/B 两个 bank，选择版本号最高的有效应用。
 */
static boolean Vbl_FindBestValidBank(uint8 *BestBank, uint32 *BestCounter)
{
    uint8 bank;
    uint8 found = 0U;
    uint32 counter = 0U;
    uint32 bestCounter = 0U;

    for (bank = 0U; bank < VBL_BANK_COUNT; ++bank) {
        if (Vbl_IsBankImageValid(bank, &counter) != FALSE) {
            if ((found == FALSE) || (counter > bestCounter)) {
                found = TRUE;
                bestCounter = counter;
                *BestBank = bank;
            }
        }
    }
    if (found != FALSE) {
        *BestCounter = bestCounter;
        return TRUE;
    }
    return FALSE;
}

/**
 * @brief  构造 OTA 挂起元数据页（含元数据与全 1 进度位图）。
 */
static void Vbl_BuildPendingPage(uint32 Length, uint32 Crc, uint32 Version,
                                 const uint8 *Signature, boolean SigRequired)
{
    uint8 i;
    uint8 byteValue;

    (void)memset(Vbl_HeaderPage, 0xFF, (size_t)VBL_PAGE_SIZE);
    Vbl_PutU32(&Vbl_HeaderPage[VBL_PEND_OFF + 0U], VBL_PEND_MAGIC);
    Vbl_PutU32(&Vbl_HeaderPage[VBL_PEND_OFF + 4U], Length);
    Vbl_PutU32(&Vbl_HeaderPage[VBL_PEND_OFF + 8U], Crc);
    Vbl_PutU32(&Vbl_HeaderPage[VBL_PEND_OFF + 12U], Version);
    Vbl_HeaderPage[VBL_PEND_OFF + 24U] = (SigRequired != FALSE) ? 1U : 0U;
    if (Signature != NULL_PTR) {
        for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
            Vbl_HeaderPage[VBL_PEND_OFF + 16U + i] = Signature[i];
        }
    }
    byteValue = Vbl_Crc8(&Vbl_HeaderPage[VBL_PEND_OFF],
                         (uint32)(VBL_PEND_OFF_CRC8 - VBL_PEND_OFF));
    Vbl_HeaderPage[VBL_PEND_OFF_CRC8] = byteValue;
    for (i = 0U; i < VBL_PROGRESS_BYTES; ++i) {
        Vbl_HeaderPage[VBL_PROGRESS_OFF + i] = 0xFFU;
    }
}

/**
 * @brief  解析挂起元数据页并判断其是否有效。
 */
static boolean Vbl_ParsePendingPage(const uint8 *Page, uint32 *Length,
                                    uint32 *Crc, uint32 *Version,
                                    uint8 *Signature, boolean *SigRequired)
{
    uint8 i;
    uint8 expected;

    if (Vbl_GetU32(&Page[VBL_PEND_OFF + 0U]) != VBL_PEND_MAGIC) {
        return FALSE;
    }
    expected = Vbl_Crc8(&Page[VBL_PEND_OFF],
                        (uint32)(VBL_PEND_OFF_CRC8 - VBL_PEND_OFF));
    if (Page[VBL_PEND_OFF_CRC8] != expected) {
        return FALSE;
    }
    *Length = Vbl_GetU32(&Page[VBL_PEND_OFF + 4U]);
    if ((*Length == 0U) || (*Length > VBL_IMAGE_CAPACITY) ||
        ((*Length % VBL_PAGE_SIZE) != 0U)) {
        return FALSE;
    }
    *Crc = Vbl_GetU32(&Page[VBL_PEND_OFF + 8U]);
    *Version = Vbl_GetU32(&Page[VBL_PEND_OFF + 12U]);
    *SigRequired = (Page[VBL_PEND_OFF + 24U] == 1U) ? TRUE : FALSE;
    for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
        Signature[i] = Page[VBL_PEND_OFF + 16U + i];
    }
    return TRUE;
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
    uint8 bestBank = 0U;
    uint32 bestCounter = 0U;

    if (Vbl_PowerOnDone == FALSE) {
        (void)memset(Vbl_Flash, 0xFF, (size_t)VBL_FLASH_SIZE);
        Vbl_InitDefaultKey();
        Vbl_SignatureRequired =
            (BSW_CFG_VBL_SIGNATURE_REQUIRED == STD_ON) ? TRUE : FALSE;
        Vbl_MinVersion = 0U;
        Vbl_PowerOnDone = TRUE;
    }
    Vbl_ResetUpdate();
    Vbl_CommittedVersion = 0U;
    if (Vbl_FindBestValidBank(&bestBank, &bestCounter) != FALSE) {
        Vbl_ActiveBank = bestBank;
        Vbl_CommittedVersion = bestCounter;
    } else {
        Vbl_ActiveBank = 0U;
    }
    Vbl_Initialized = TRUE;
}

boolean Vbl_CheckAppValid(void)
{
    uint8 bestBank = 0U;
    uint32 bestCounter = 0U;

    if (Vbl_Initialized == FALSE) {
        return FALSE;
    }
    if (Vbl_FindBestValidBank(&bestBank, &bestCounter) != FALSE) {
        Vbl_ActiveBank = bestBank;
        Vbl_CommittedVersion = bestCounter;
        return TRUE;
    }
    return FALSE;
}

Std_ReturnType Vbl_WriteAppValidFlag(boolean Valid)
{
    uint32 length = 0U;
    uint32 crc = 0U;
    uint32 counter = 0U;
    uint32 actual = 0U;
    boolean storedValid = FALSE;
    uint8 bestBank = Vbl_ActiveBank;
    uint32 bestCounter = 0U;
    uint8 signature[VBL_SIGNATURE_SIZE];
    uint8 i;

    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Vbl_FindBestValidBank(&bestBank, &bestCounter) != FALSE) {
        Vbl_ActiveBank = bestBank;
    }
    if (Vbl_ParseHeaderAtBank(bestBank, &length, &crc, &storedValid,
                              &counter) == FALSE) {
        if (Valid == FALSE) {
            (void)Vbl_Hal_Erase(Vbl_BankPhysical(bestBank, VBL_APP_AREA_START),
                                VBL_PAGE_SIZE);
            return E_OK;
        }
        return E_NOT_OK;
    }
    for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
        signature[i] = Vbl_HeaderPage[VBL_HDR_OFF_SIGNATURE + i];
    }

    if (Valid == FALSE) {
        Vbl_BuildHeaderPage(length, crc, FALSE, counter, signature);
        return Vbl_StoreHeaderPageAtBank(bestBank);
    }

    if (Vbl_ComputeBankCrc(bestBank, length, &actual) != E_OK) {
        return E_NOT_OK;
    }
    if (actual != crc) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE, BSW_E_INTERNAL);
        return E_NOT_OK;
    }
    if (Vbl_SignatureRequired != FALSE) {
        if (Vbl_ComputeBankSignature(bestBank, length, signature) != E_OK) {
            return E_NOT_OK;
        }
    }
    Vbl_BuildHeaderPage(length, crc, TRUE, counter, signature);
    return Vbl_StoreHeaderPageAtBank(bestBank);
}

static Std_ReturnType Vbl_StartUpdateInternal(uint32 ImageLength,
                                              uint32 ImageCrc32,
                                              uint32 ImageVersion,
                                              const uint8 *Signature,
                                              boolean RequireSignature)
{
    uint8 bestBank = 0U;
    uint32 bestCounter = 0U;
    boolean haveValid;
    uint8 targetBank;

    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_INIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((ImageLength == 0U) || (ImageLength > VBL_IMAGE_CAPACITY) ||
        ((ImageLength % VBL_PAGE_SIZE) != 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_INIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (RequireSignature != FALSE && Signature == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_INIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    haveValid = Vbl_FindBestValidBank(&bestBank, &bestCounter);
    if ((haveValid != FALSE) &&
        (ImageVersion <= bestCounter)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_INIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (ImageVersion < Vbl_MinVersion) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_INIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    targetBank = (haveValid != FALSE) ? (uint8)(bestBank ^ 1U) : 0U;
    if (Vbl_Hal_Erase(Vbl_BankPhysical(targetBank, VBL_APP_AREA_START),
                      VBL_BANK_SIZE) != E_OK) {
        return E_NOT_OK;
    }
    Vbl_ResetUpdate();
    Vbl_BuildPendingPage(ImageLength, ImageCrc32, ImageVersion, Signature,
                         RequireSignature);
    if (Vbl_Hal_Write(Vbl_BankPhysical(targetBank, VBL_APP_AREA_START),
                      Vbl_HeaderPage, VBL_PAGE_SIZE) != E_OK) {
        return E_NOT_OK;
    }
    Vbl_UpdateBank = targetBank;
    Vbl_ImageLength = ImageLength;
    Vbl_ExpectedCrc = ImageCrc32;
    Vbl_UpdateVersion = ImageVersion;
    Vbl_UpdateSigRequired = RequireSignature;
    if (Signature != NULL_PTR) {
        (void)memcpy(Vbl_ExpectedSignature, Signature,
                     sizeof(Vbl_ExpectedSignature));
    }
    Vbl_RunningCrc = 0xFFFFFFFFU;
    Vbl_Written = 0U;
    Vbl_Cursor = VBL_IMAGE_START;
    Vbl_UpdateActive = TRUE;
    return E_OK;
}

Std_ReturnType Vbl_StartUpdate(uint32 ImageLength, uint32 ImageCrc32)
{
    uint8 bestBank = 0U;
    uint32 bestCounter = 0U;
    uint32 nextVersion;

    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_INIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Vbl_FindBestValidBank(&bestBank, &bestCounter) == FALSE) {
        bestCounter = 0U;
    }
    nextVersion = bestCounter + 1U;
    if (nextVersion < Vbl_MinVersion) {
        nextVersion = Vbl_MinVersion;
    }
    return Vbl_StartUpdateInternal(ImageLength, ImageCrc32, nextVersion,
                                   NULL_PTR, Vbl_SignatureRequired);
}

Std_ReturnType Vbl_StartUpdateEx(uint32 ImageLength, uint32 ImageCrc32,
                                 uint32 ImageVersion,
                                 const uint8 *Signature)
{
    return Vbl_StartUpdateInternal(ImageLength, ImageCrc32, ImageVersion,
                                   Signature, Vbl_SignatureRequired);
}

/**
 * @brief  计算进度位图中已连续写入的页数。
 */
static uint32 Vbl_CountWrittenPages(const uint8 *Page)
{
    uint32 pageCount = 0U;
    uint32 maxPages = VBL_IMAGE_CAPACITY / VBL_PAGE_SIZE;
    uint8 byteValue;
    uint8 bitIndex;

    for (pageCount = 0U; pageCount < maxPages; ++pageCount) {
        byteValue = Page[VBL_PROGRESS_OFF + (pageCount / 8U)];
        bitIndex = (uint8)(pageCount % 8U);
        if ((byteValue & (uint8)(1U << bitIndex)) != 0U) {
            break;
        }
    }
    return pageCount;
}

Std_ReturnType Vbl_ResumeUpdate(void)
{
    uint8 bestBank = 0U;
    uint32 bestCounter = 0U;
    boolean haveValid;
    uint8 targetBank;
    uint32 length = 0U;
    uint32 crc = 0U;
    uint32 version = 0U;
    boolean sigRequired = FALSE;
    uint8 signature[VBL_SIGNATURE_SIZE];
    uint32 writtenPages;
    uint32 written;
    uint32 offset;
    uint32 running = 0xFFFFFFFFU;

    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_INIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    haveValid = Vbl_FindBestValidBank(&bestBank, &bestCounter);
    targetBank = (haveValid != FALSE) ? (uint8)(bestBank ^ 1U) : 0U;
    if (Vbl_Hal_Read(Vbl_BankPhysical(targetBank, VBL_APP_AREA_START),
                     Vbl_HeaderPage, VBL_PAGE_SIZE) != E_OK) {
        return E_NOT_OK;
    }
    if (Vbl_ParsePendingPage(Vbl_HeaderPage, &length, &crc, &version,
                             signature, &sigRequired) == FALSE) {
        return E_NOT_OK;
    }
    writtenPages = Vbl_CountWrittenPages(Vbl_HeaderPage);
    written = writtenPages * VBL_PAGE_SIZE;
    if (written > length) {
        return E_NOT_OK;
    }
    offset = 0U;
    while (offset < written) {
        if (Vbl_Hal_Read(Vbl_BankPhysical(targetBank, VBL_IMAGE_START + offset),
                         Vbl_PageBuffer, VBL_PAGE_SIZE) != E_OK) {
            return E_NOT_OK;
        }
        running = Vbl_Crc32Update(running, Vbl_PageBuffer, VBL_PAGE_SIZE);
        offset += VBL_PAGE_SIZE;
    }
    Vbl_ResetUpdate();
    Vbl_UpdateBank = targetBank;
    Vbl_ImageLength = length;
    Vbl_ExpectedCrc = crc;
    Vbl_UpdateVersion = version;
    Vbl_UpdateSigRequired = sigRequired;
    (void)memcpy(Vbl_ExpectedSignature, signature,
                 sizeof(Vbl_ExpectedSignature));
    Vbl_RunningCrc = running;
    Vbl_Written = written;
    Vbl_Cursor = VBL_IMAGE_START + written;
    Vbl_UpdateActive = TRUE;
    Vbl_UpdatePending = (written == length) ? TRUE : FALSE;
    return E_OK;
}

Std_ReturnType Vbl_GetUpdateProgress(uint32 *Written, uint32 *Total)
{
    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Written == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *Written = (Vbl_UpdateActive != FALSE) ? Vbl_Written : 0U;
    if (Total != NULL_PTR) {
        *Total = (Vbl_UpdateActive != FALSE) ? Vbl_ImageLength : 0U;
    }
    return E_OK;
}

void Vbl_SetSignatureRequired(boolean Required)
{
    Vbl_SignatureRequired = Required;
}

Std_ReturnType Vbl_GetSignatureRequired(boolean *Required)
{
    if (Required == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *Required = Vbl_SignatureRequired;
    return E_OK;
}

Std_ReturnType Vbl_SetSignatureKey(const uint8 *Key, uint8 Length)
{
    uint8 i;

    if (Key == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Length == 0U) || (Length > 16U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    for (i = 0U; i < 16U; ++i) {
        Vbl_SignatureKey[i] = (i < Length) ? Key[i] : 0U;
    }
    return E_OK;
}

Std_ReturnType Vbl_CalculateSignature(const uint8 *Data, uint32 Length,
                                      uint8 *Signature)
{
    uint64 hash = (uint64)0xCBF29CE484222325ULL;
    uint8 i;

    if ((Data == NULL_PTR) || (Signature == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    hash = Vbl_FnvUpdate(hash, Vbl_SignatureKey,
                         (uint32)sizeof(Vbl_SignatureKey));
    hash = Vbl_FnvUpdate(hash, Data, Length);
    hash = Vbl_FnvUpdate(hash, Vbl_SignatureKey,
                         (uint32)sizeof(Vbl_SignatureKey));
    for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
        Signature[i] = (uint8)((hash >> (8U * i)) & 0xFFU);
    }
    return E_OK;
}

Std_ReturnType Vbl_SetMinVersion(uint32 Version)
{
    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Vbl_MinVersion = Version;
    return E_OK;
}

Std_ReturnType Vbl_GetVersion(uint32 *Version)
{
    uint8 bestBank = 0U;
    uint32 bestCounter = 0U;

    if (Version == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Vbl_FindBestValidBank(&bestBank, &bestCounter) != FALSE) {
        Vbl_ActiveBank = bestBank;
        Vbl_CommittedVersion = bestCounter;
    } else {
        bestCounter = 0U;
    }
    *Version = bestCounter;
    return E_OK;
}

Std_ReturnType Vbl_GetActiveBank(uint8 *Bank)
{
    if (Bank == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *Bank = Vbl_ActiveBank;
    return E_OK;
}

Std_ReturnType Vbl_Rollback(void)
{
    uint8 current = 0U;
    uint8 other;
    uint32 otherCounter = 0U;
    uint8 bestBank = 0U;
    uint32 bestCounter = 0U;
    uint32 dummyLength = 0U;
    uint32 dummyCrc = 0U;
    boolean dummyValid = FALSE;
    uint32 dummyCounter = 0U;
    boolean found;

    if (Vbl_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    found = Vbl_FindBestValidBank(&bestBank, &bestCounter);
    if (found == FALSE) {
        return E_NOT_OK;
    }
    current = bestBank;
    other = (uint8)(current ^ 1U);
    if (Vbl_IsBankImageValid(other, &otherCounter) == FALSE) {
        return E_NOT_OK;
    }
    if (Vbl_ParseHeaderAtBank(current, &dummyLength, &dummyCrc,
                              &dummyValid, &dummyCounter) == FALSE) {
        return E_NOT_OK;
    }
    /* 作废当前 bank 头，重启后自动回退到另一有效 bank。 */
    if (Vbl_Hal_Erase(Vbl_BankPhysical(current, VBL_APP_AREA_START),
                      VBL_PAGE_SIZE) != E_OK) {
        return E_NOT_OK;
    }
    Vbl_ActiveBank = other;
    Vbl_CommittedVersion = otherCounter;
    return E_OK;
}

Std_ReturnType Vbl_MemoryMemDataErase(uint32 Address, uint32 Length)
{
    uint8 targetBank;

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
    if (!Vbl_IsBankRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    targetBank = (Vbl_UpdateActive != FALSE) ? Vbl_UpdateBank : Vbl_ActiveBank;
    if (Vbl_Hal_Erase(Vbl_BankPhysical(targetBank, Address), Length) != E_OK) {
        return E_NOT_OK;
    }

    /* 擦除后旧会话失效，OTA 需重新调用 Vbl_StartUpdate。 */
    Vbl_ResetUpdate();
    return E_OK;
}

Std_ReturnType Vbl_MemoryMemDataWrite(uint32 Address, const uint8 *Data,
                                      uint32 Length)
{
    uint8 pageCount;
    uint32 pageSize;
    uint32 pageIndex;
    uint32 byteIndex;
    uint8 bitMask;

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
    if ((Address < VBL_IMAGE_START) ||
        (Address >= VBL_BANK_SIZE) ||
        (Length > (VBL_BANK_SIZE - Address))) {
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
    if (((Vbl_Written + Length) > Vbl_ImageLength) ||
        ((Address - VBL_IMAGE_START + Length) > VBL_IMAGE_CAPACITY)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Vbl_Hal_Write(Vbl_BankPhysical(Vbl_UpdateBank, Address), Data,
                      Length) != E_OK) {
        return E_NOT_OK;
    }

    Vbl_RunningCrc = Vbl_Crc32Update(Vbl_RunningCrc, Data, Length);
    Vbl_Written += Length;
    Vbl_Cursor += Length;

    /* 更新头页中的进度位图（每个镜像页对应一个位）。 */
    if (Vbl_Hal_Read(Vbl_BankPhysical(Vbl_UpdateBank, VBL_APP_AREA_START),
                     Vbl_HeaderPage, VBL_PAGE_SIZE) != E_OK) {
        return E_NOT_OK;
    }
    pageSize = VBL_PAGE_SIZE;
    for (pageCount = 0U; pageCount < (uint8)(Length / pageSize); ++pageCount) {
        pageIndex = (Address - VBL_IMAGE_START) / pageSize + pageCount;
        byteIndex = VBL_PROGRESS_OFF + (pageIndex / 8U);
        bitMask = (uint8)(1U << (pageIndex % 8U));
        Vbl_HeaderPage[byteIndex] =
            (uint8)(Vbl_HeaderPage[byteIndex] & (uint8)(~bitMask));
    }
    if (Vbl_Hal_Write(Vbl_BankPhysical(Vbl_UpdateBank, VBL_APP_AREA_START),
                      Vbl_HeaderPage, VBL_PAGE_SIZE) != E_OK) {
        return E_NOT_OK;
    }

    if (Vbl_Written == Vbl_ImageLength) {
        Vbl_UpdatePending = TRUE;
    }
    return E_OK;
}

Std_ReturnType Vbl_MemoryMemDataRead(uint32 Address, uint8 *Data,
                                     uint32 Length)
{
    uint8 bank;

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
    if (!Vbl_IsBankRangeValid(Address, Length)) {
        BSW_DET_REPORT(BSW_MODULE_ID_VBL, BSW_API_RECEIVE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    bank = (Vbl_UpdateActive != FALSE) ? Vbl_UpdateBank : Vbl_ActiveBank;
    return Vbl_Hal_Read(Vbl_BankPhysical(bank, Address), Data, Length);
}

Std_ReturnType Vbl_MainFunction(void)
{
    uint32 actual;
    uint8 signature[VBL_SIGNATURE_SIZE];
    uint8 i;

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
        (void)Vbl_Hal_Erase(Vbl_BankPhysical(Vbl_UpdateBank,
                                             VBL_APP_AREA_START),
                            VBL_PAGE_SIZE);
        Vbl_ResetUpdate();
        return E_NOT_OK;
    }
    if (Vbl_UpdateSigRequired != FALSE) {
        if (Vbl_ComputeBankSignature(Vbl_UpdateBank, Vbl_ImageLength,
                                     signature) != E_OK) {
            (void)Vbl_Hal_Erase(Vbl_BankPhysical(Vbl_UpdateBank,
                                                 VBL_APP_AREA_START),
                                VBL_PAGE_SIZE);
            Vbl_ResetUpdate();
            return E_NOT_OK;
        }
        for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
            if (signature[i] != Vbl_ExpectedSignature[i]) {
                (void)Vbl_Hal_Erase(Vbl_BankPhysical(Vbl_UpdateBank,
                                                     VBL_APP_AREA_START),
                                    VBL_PAGE_SIZE);
                Vbl_ResetUpdate();
                return E_NOT_OK;
            }
        }
    } else {
        for (i = 0U; i < VBL_SIGNATURE_SIZE; ++i) {
            signature[i] = 0xFFU;
        }
    }

    Vbl_BuildHeaderPage(Vbl_ImageLength, actual, TRUE, Vbl_UpdateVersion,
                        signature);
    if (Vbl_StoreHeaderPageAtBank(Vbl_UpdateBank) != E_OK) {
        Vbl_ResetUpdate();
        return E_NOT_OK;
    }
    Vbl_ActiveBank = Vbl_UpdateBank;
    Vbl_CommittedVersion = Vbl_UpdateVersion;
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
