/**
 * @file    KeyM.c
 * @brief   KeyM 实现：加密 NV 存储、两代原子更新、访问控制、派生与安全擦除。
 */

#include "KeyM.h"
#include "Crypto.h"
#include "Det.h"

/** @brief 密钥校验多项式（CRC-8/SAE-J1850 简化形式，仅用于完整性检测）。 */
#define KEYM_CRC_POLY           ((uint8)0x1DU)
#define KEYM_CRC_INIT           ((uint8)0xFFU)
/** @brief NV 映像魔数（'KY1M'）。 */
#define KEYM_NV_MAGIC           ((uint32)0x4B59314DUL)
/** @brief 每把密钥占用两个代次块。 */
#define KEYM_NV_BANKS           ((uint8)2U)
/** @brief NV 映像内字段偏移。 */
#define KEYM_NV_OFF_MAGIC       ((uint32)0U)
#define KEYM_NV_OFF_KEYID       ((uint32)4U)
#define KEYM_NV_OFF_GEN         ((uint32)8U)
#define KEYM_NV_OFF_KEYLEN      ((uint32)12U)
#define KEYM_NV_OFF_ENCKEY      ((uint32)16U)
#define KEYM_NV_OFF_TAG         ((uint32)32U)
#define KEYM_NV_TAG_LEN         ((uint32)16U)
#define KEYM_NV_TAG_INPUT_LEN   ((uint32)32U)

/*==============================================================================
 * 常量配置
 *============================================================================*/
#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief 密钥静态配置（8 把密钥；key6 为一次性根密钥且权限受限）。 */
static const KeyM_KeyConfigType KeyM_KeyConfig[BSW_CFG_KEYM_MAX_KEY] = {
    { 0U, KEYM_KEY_TYPE_SYMMETRIC, 16U, 0xFFU,
      (uint16)(KEYM_NVM_BLOCK_BASE + 0U), 0U, FALSE },
    { 1U, KEYM_KEY_TYPE_SYMMETRIC, 16U, 0xFFU,
      (uint16)(KEYM_NVM_BLOCK_BASE + 2U), 1U, FALSE },
    { 2U, KEYM_KEY_TYPE_SYMMETRIC, 16U, 0xFFU,
      (uint16)(KEYM_NVM_BLOCK_BASE + 4U), 2U, FALSE },
    { 3U, KEYM_KEY_TYPE_SYMMETRIC, 16U, 0xFFU,
      (uint16)(KEYM_NVM_BLOCK_BASE + 6U), 3U, FALSE },
    { 4U, KEYM_KEY_TYPE_SYMMETRIC, 16U, 0xFFU,
      (uint16)(KEYM_NVM_BLOCK_BASE + 8U), 4U, FALSE },
    { 5U, KEYM_KEY_TYPE_MAC, 16U, 0xFFU,
      (uint16)(KEYM_NVM_BLOCK_BASE + 10U), 5U, FALSE },
    { 6U, KEYM_KEY_TYPE_ROOT, 16U, 0x03U,
      (uint16)(KEYM_NVM_BLOCK_BASE + 12U), 6U, TRUE },
    { 7U, KEYM_KEY_TYPE_SESSION, 16U, 0xFFU,
      (uint16)(KEYM_NVM_BLOCK_BASE + 14U), 7U, FALSE }
};

/** @brief 内置密钥封装根密钥（仅用于 NV 密钥加解密派生，不对外暴露）。 */
static const uint8 KeyM_WrapRoot[KEYM_KEY_LEN] = {
    0x53U, 0x43U, 0x4FU, 0x53U, 0x2DU, 0x4BU, 0x45U, 0x59U,
    0x57U, 0x52U, 0x41U, 0x50U, 0x2DU, 0x52U, 0x4FU, 0x4FU
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief 单个 RAM 密钥槽。 */
typedef struct KeyM_KeySlotType_tag {
    uint8   data[KEYM_KEY_LEN];
    uint8   checksum;
    uint8   status;
    boolean provisioned;
    boolean loaded;
} KeyM_KeySlotType;

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static KeyM_KeySlotType KeyM_Keys[KEYM_NUM_KEYS];
static KeyM_StatisticsType KeyM_Stats;
static uint8 KeyM_NvStorage[BSW_CFG_KEYM_MAX_KEY * 2U][KEYM_NV_BLOCK_SIZE];
static boolean KeyM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define KEYM_WEAK   __attribute__((weak))
#else
#define KEYM_WEAK
#endif

/**
 * @brief  安全清零（volatile 防止优化消除）。
 */
static void KeyM_SecureZero(volatile uint8 *dst, uint32 length)
{
    uint32 i;

    for (i = 0U; i < length; ++i) {
        dst[i] = 0U;
    }
}

/**
 * @brief  普通缓冲区拷贝（不支持重叠）。
 */
static void KeyM_MemCopy(uint8 *dst, const uint8 *src, uint32 length)
{
    uint32 i;

    for (i = 0U; i < length; ++i) {
        dst[i] = src[i];
    }
}

/**
 * @brief  常数时间比较。
 */
static boolean KeyM_ConstantTimeEqual(const uint8 *left, const uint8 *right,
                                      uint32 length)
{
    uint8 diff = 0U;
    uint32 i;

    for (i = 0U; i < length; ++i) {
        diff = (uint8)(diff | (uint8)(left[i] ^ right[i]));
    }
    return (diff == 0U) ? TRUE : FALSE;
}

/**
 * @brief  大端 32 位写入/读取。
 */
static void KeyM_PutU32(uint8 *dst, uint32 value)
{
    dst[0] = (uint8)(value >> 24U);
    dst[1] = (uint8)(value >> 16U);
    dst[2] = (uint8)(value >> 8U);
    dst[3] = (uint8)value;
}

static uint32 KeyM_GetU32(const uint8 *src)
{
    return ((uint32)src[0] << 24U) |
           ((uint32)src[1] << 16U) |
           ((uint32)src[2] << 8U) |
           ((uint32)src[3]);
}

/**
 * @brief  计算密钥槽的 8 位校验和。
 */
static uint8 KeyM_ComputeChecksum(const uint8 *data, uint32 length)
{
    uint8 crc = KEYM_CRC_INIT;
    uint32 i;
    uint8 bit;

    for (i = 0U; i < length; ++i) {
        crc = (uint8)(crc ^ data[i]);
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x80U) != 0U) {
                crc = (uint8)((uint8)(crc << 1U) ^ KEYM_CRC_POLY);
            } else {
                crc = (uint8)(crc << 1U);
            }
        }
    }
    return crc;
}

/**
 * @brief  密钥槽标识合法性检查。
 */
static boolean KeyM_IsValidId(uint32 keyId)
{
    return (keyId < KEYM_NUM_KEYS) ? TRUE : FALSE;
}

/**
 * @brief  取密钥静态配置。
 */
static const KeyM_KeyConfigType *KeyM_GetConfigPtr(uint32 keyId)
{
    if (KeyM_IsValidId(keyId) == FALSE) {
        return NULL_PTR;
    }
    return &KeyM_KeyConfig[keyId];
}

/**
 * @brief  由内置根密钥与 keyId 派生本密钥的封装密钥。
 */
static void KeyM_DeriveWrapKey(const KeyM_KeyConfigType *pCfg,
                               uint8 wrapKey[KEYM_KEY_LEN])
{
    uint8 idBytes[4];

    KeyM_PutU32(idBytes, pCfg->keyId);
    Crypto_Aes128CmacRaw(KeyM_WrapRoot, idBytes, 4U, wrapKey);
}

/**
 * @brief  构造一条 NV 密文映像（16 字节头 + 16 字节密文 + 16 字节 CMAC 标签）。
 */
static void KeyM_BuildImage(const KeyM_KeyConfigType *pCfg,
                            const uint8 key[KEYM_KEY_LEN], uint32 generation,
                            uint8 image[KEYM_NV_BLOCK_SIZE])
{
    uint8 wrapKey[KEYM_KEY_LEN];
    uint8 encKey[KEYM_KEY_LEN];
    uint8 tag[KEYM_NV_TAG_LEN];
    uint32 i;

    KeyM_DeriveWrapKey(pCfg, wrapKey);
    for (i = 0U; i < (uint32)KEYM_NV_BLOCK_SIZE; ++i) {
        image[i] = 0U;
    }
    KeyM_PutU32(&image[KEYM_NV_OFF_MAGIC], KEYM_NV_MAGIC);
    KeyM_PutU32(&image[KEYM_NV_OFF_KEYID], pCfg->keyId);
    KeyM_PutU32(&image[KEYM_NV_OFF_GEN], generation);
    image[KEYM_NV_OFF_KEYLEN] = pCfg->keyLen;
    Crypto_Aes128EncryptBlockRaw(wrapKey, key, encKey);
    KeyM_MemCopy(&image[KEYM_NV_OFF_ENCKEY], encKey, KEYM_KEY_LEN);
    Crypto_Aes128CmacRaw(wrapKey, image, KEYM_NV_TAG_INPUT_LEN, tag);
    KeyM_MemCopy(&image[KEYM_NV_OFF_TAG], tag, KEYM_NV_TAG_LEN);

    KeyM_SecureZero(wrapKey, KEYM_KEY_LEN);
    KeyM_SecureZero(encKey, KEYM_KEY_LEN);
    KeyM_SecureZero(tag, KEYM_NV_TAG_LEN);
}

/**
 * @brief  校验并解出 NV 映像中的密钥与代次。
 */
static Std_ReturnType KeyM_ValidateImage(const KeyM_KeyConfigType *pCfg,
                                         const uint8 image[KEYM_NV_BLOCK_SIZE],
                                         uint32 *pGeneration,
                                         uint8 keyOut[KEYM_KEY_LEN])
{
    uint8 wrapKey[KEYM_KEY_LEN];
    uint8 tagCalc[KEYM_NV_TAG_LEN];
    boolean tagOk;

    if ((KeyM_GetU32(&image[KEYM_NV_OFF_MAGIC]) != KEYM_NV_MAGIC) ||
        (KeyM_GetU32(&image[KEYM_NV_OFF_KEYID]) != pCfg->keyId) ||
        (image[KEYM_NV_OFF_KEYLEN] != pCfg->keyLen)) {
        return E_NOT_OK;
    }
    *pGeneration = KeyM_GetU32(&image[KEYM_NV_OFF_GEN]);
    if (*pGeneration == 0UL) {
        return E_NOT_OK;
    }

    KeyM_DeriveWrapKey(pCfg, wrapKey);
    Crypto_Aes128CmacRaw(wrapKey, image, KEYM_NV_TAG_INPUT_LEN, tagCalc);
    tagOk = KeyM_ConstantTimeEqual(tagCalc, &image[KEYM_NV_OFF_TAG],
                                   KEYM_NV_TAG_LEN);
    if (tagOk == TRUE) {
        Crypto_Aes128DecryptBlockRaw(wrapKey, &image[KEYM_NV_OFF_ENCKEY],
                                     keyOut);
    }
    KeyM_SecureZero(wrapKey, KEYM_KEY_LEN);
    KeyM_SecureZero(tagCalc, KEYM_NV_TAG_LEN);
    return (tagOk == TRUE) ? E_OK : E_NOT_OK;
}

/**
 * @brief  扫描两代 NV 块，选出代次最高的有效密钥。
 */
static Std_ReturnType KeyM_FindBestImage(const KeyM_KeyConfigType *pCfg,
                                         uint32 *pGeneration,
                                         uint8 keyOut[KEYM_KEY_LEN],
                                         uint8 *pBank)
{
    uint8 image[KEYM_NV_BLOCK_SIZE];
    uint8 candKey[KEYM_KEY_LEN];
    uint32 bestGen = 0UL;
    uint8 bestBank = 0U;
    boolean found = FALSE;
    uint8 bank;
    uint32 i;

    for (bank = 0U; bank < KEYM_NV_BANKS; ++bank) {
        uint16 blockId = (uint16)(pCfg->nvmBlockId + bank);
        uint32 gen = 0UL;

        if (KeyM_Hal_ReadBlock(blockId, image, KEYM_NV_BLOCK_SIZE) != E_OK) {
            continue;
        }
        if (KeyM_ValidateImage(pCfg, image, &gen, candKey) == E_OK) {
            if ((found == FALSE) || (gen > bestGen)) {
                found = TRUE;
                bestGen = gen;
                bestBank = bank;
                for (i = 0U; i < KEYM_KEY_LEN; ++i) {
                    keyOut[i] = candKey[i];
                }
            }
        }
        KeyM_SecureZero(candKey, KEYM_KEY_LEN);
    }
    KeyM_SecureZero(image, KEYM_NV_BLOCK_SIZE);

    if (found == TRUE) {
        *pGeneration = bestGen;
        if (pBank != NULL_PTR) {
            *pBank = bestBank;
        }
        return E_OK;
    }
    return E_NOT_OK;
}

/**
 * @brief  密钥是否已在 NV 存储中有效存在。
 */
static boolean KeyM_StorageExists(const KeyM_KeyConfigType *pCfg)
{
    uint8 key[KEYM_KEY_LEN];
    uint32 generation = 0UL;
    Std_ReturnType result;

    result = KeyM_FindBestImage(pCfg, &generation, key, NULL_PTR);
    KeyM_SecureZero(key, KEYM_KEY_LEN);
    return (result == E_OK) ? TRUE : FALSE;
}

/**
 * @brief  原子写入新代次密钥：写非活动块、回读校验；失败保留旧代。
 */
static Std_ReturnType KeyM_WriteImageAtomic(const KeyM_KeyConfigType *pCfg,
                                            const uint8 key[KEYM_KEY_LEN],
                                            uint32 *pGeneration)
{
    uint8 img[KEYM_NV_BLOCK_SIZE];
    uint8 readBack[KEYM_NV_BLOCK_SIZE];
    uint8 oldKey[KEYM_KEY_LEN];
    uint32 oldGen = 0UL;
    uint32 newGen;
    uint8 oldBank = 0U;
    uint8 newBank;
    boolean found;
    Std_ReturnType result;
    uint16 blockId;

    found = (KeyM_FindBestImage(pCfg, &oldGen, oldKey, &oldBank) == E_OK)
                ? TRUE : FALSE;
    KeyM_SecureZero(oldKey, KEYM_KEY_LEN);
    newGen = oldGen + 1UL;
    if (newGen == 0UL) {
        newGen = 1UL;
    }
    if (found == TRUE) {
        newBank = (oldBank == 0U) ? 1U : 0U;
    } else {
        newBank = 0U;
    }

    KeyM_BuildImage(pCfg, key, newGen, img);
    blockId = (uint16)(pCfg->nvmBlockId + newBank);
    result = KeyM_Hal_WriteBlock(blockId, img, KEYM_NV_BLOCK_SIZE);
    if (result == E_OK) {
        if (KeyM_Hal_ReadBlock(blockId, readBack, KEYM_NV_BLOCK_SIZE) != E_OK) {
            result = E_NOT_OK;
        } else if (KeyM_ConstantTimeEqual(img, readBack,
                                          KEYM_NV_BLOCK_SIZE) == FALSE) {
            result = E_NOT_OK;
        } else {
            /* 回读内容已确认完整。 */
        }
    }
    if (result != E_OK) {
        ++KeyM_Stats.StorageFailures;
    } else {
        *pGeneration = newGen;
    }
    KeyM_SecureZero(img, KEYM_NV_BLOCK_SIZE);
    KeyM_SecureZero(readBack, KEYM_NV_BLOCK_SIZE);
    KeyM_SecureZero(oldKey, KEYM_KEY_LEN);
    return result;
}

/**
 * @brief  写入 RAM 密钥槽。
 */
static void KeyM_InstallRamSlot(const KeyM_KeyConfigType *pCfg,
                                const uint8 key[KEYM_KEY_LEN])
{
    KeyM_KeySlotType *slot = &KeyM_Keys[pCfg->ramSlotIdx];
    uint32 i;

    for (i = 0U; i < KEYM_KEY_LEN; ++i) {
        slot->data[i] = key[i];
    }
    slot->checksum = KeyM_ComputeChecksum(key, KEYM_KEY_LEN);
    slot->status = KEYM_STATUS_VALID;
    slot->provisioned = TRUE;
    slot->loaded = TRUE;
}

/**
 * @brief  清空单个 RAM 槽（安全清零）。
 */
static void KeyM_ClearRamSlot(KeyM_KeySlotType *slot, boolean provisioned)
{
    KeyM_SecureZero(slot->data, KEYM_KEY_LEN);
    slot->checksum = 0U;
    slot->status = KEYM_STATUS_INVALID;
    slot->loaded = FALSE;
    slot->provisioned = provisioned;
}

/**
 * @brief  从 NV 存储内部加载密钥到输出缓冲（不做权限校验）。
 */
static Std_ReturnType KeyM_LoadInternal(uint32 keyId, uint8 keyOut[KEYM_KEY_LEN])
{
    const KeyM_KeyConfigType *pCfg = KeyM_GetConfigPtr(keyId);
    uint32 generation = 0UL;

    if (pCfg == NULL_PTR) {
        return E_NOT_OK;
    }
    return KeyM_FindBestImage(pCfg, &generation, keyOut, NULL_PTR);
}

/**
 * @brief  填充随机字节（用于安全擦除覆盖）。
 */
static void KeyM_RandomFill(uint8 *buf, uint32 length)
{
    uint32 state = 0xA5A5A5A5UL;
    uint32 i;

    if (Crypto_RandomGenerate(buf, length) == E_OK) {
        return;
    }
    for (i = 0U; i < length; ++i) {
        state = (state * 1664525UL) + 1013904223UL;
        buf[i] = (uint8)(state >> 24U);
    }
}

/*==============================================================================
 * HAL（弱符号，默认静态模拟 NV 存储）
 *============================================================================*/

KEYM_WEAK Std_ReturnType KeyM_Hal_ReadBlock(uint16 blockId, uint8 *pData,
                                            uint16 length)
{
    uint32 index;
    uint16 i;

    if ((pData == NULL_PTR) || (length != KEYM_NV_BLOCK_SIZE) ||
        (blockId < KEYM_NVM_BLOCK_BASE)) {
        return E_NOT_OK;
    }
    index = (uint32)(blockId - KEYM_NVM_BLOCK_BASE);
    if (index >= (uint32)(BSW_CFG_KEYM_MAX_KEY * 2U)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        pData[i] = KeyM_NvStorage[index][i];
    }
    return E_OK;
}

KEYM_WEAK Std_ReturnType KeyM_Hal_WriteBlock(uint16 blockId,
                                             const uint8 *pData,
                                             uint16 length)
{
    uint32 index;
    uint16 i;

    if ((pData == NULL_PTR) || (length != KEYM_NV_BLOCK_SIZE) ||
        (blockId < KEYM_NVM_BLOCK_BASE)) {
        return E_NOT_OK;
    }
    index = (uint32)(blockId - KEYM_NVM_BLOCK_BASE);
    if (index >= (uint32)(BSW_CFG_KEYM_MAX_KEY * 2U)) {
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        KeyM_NvStorage[index][i] = pData[i];
    }
    return E_OK;
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void KeyM_Init(void)
{
    uint32 keyId;

    for (keyId = 0U; keyId < KEYM_NUM_KEYS; ++keyId) {
        KeyM_ClearRamSlot(&KeyM_Keys[keyId], FALSE);
    }
    KeyM_Initialized = TRUE;
}

void KeyM_FormatStorage(void)
{
    uint32 keyId;

    for (keyId = 0U; keyId < KEYM_NUM_KEYS; ++keyId) {
        KeyM_ClearRamSlot(&KeyM_Keys[keyId], FALSE);
    }
    KeyM_SecureZero((volatile uint8 *)KeyM_NvStorage,
                    (uint32)sizeof(KeyM_NvStorage));
    KeyM_SecureZero((volatile uint8 *)&KeyM_Stats, (uint32)sizeof(KeyM_Stats));
}

Std_ReturnType KeyM_GetKey(uint32 keyId, uint8 *key, uint32 *keyLength)
{
    uint32 i;
    KeyM_KeySlotType *slot;

    if ((key == NULL_PTR) || (keyLength == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_KEY,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_KEY, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (*keyLength < KEYM_KEY_LEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_KEY,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    slot = &KeyM_Keys[keyId];
    if ((KeyM_Initialized == FALSE) || (slot->status != KEYM_STATUS_VALID) ||
        (slot->loaded == FALSE)) {
        return E_NOT_OK;
    }
    if (KeyM_ComputeChecksum(slot->data, KEYM_KEY_LEN) != slot->checksum) {
        slot->status = KEYM_STATUS_INVALID;
        slot->loaded = FALSE;
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_KEY,
                       BSW_E_INTERNAL);
        return E_NOT_OK;
    }

    for (i = 0U; i < KEYM_KEY_LEN; ++i) {
        key[i] = slot->data[i];
    }
    *keyLength = KEYM_KEY_LEN;
    return E_OK;
}

Std_ReturnType KeyM_SetKey(uint32 keyId, const uint8 *key, uint32 keyLength)
{
    const KeyM_KeyConfigType *pCfg;
    uint32 generation = 0UL;

    if (key == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_SET_KEY,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_SET_KEY, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (keyLength != KEYM_KEY_LEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_SET_KEY,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (KeyM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_SET_KEY,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    pCfg = &KeyM_KeyConfig[keyId];
    if ((pCfg->writeOnce == TRUE) && (KeyM_StorageExists(pCfg) == TRUE)) {
        ++KeyM_Stats.AccessDenied;
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_SET_KEY,
                       BSW_E_ACCESS_DENIED);
        return E_NOT_OK;
    }
    if (KeyM_WriteImageAtomic(pCfg, key, &generation) != E_OK) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_SET_KEY, BSW_E_INTERNAL);
        return E_NOT_OK;
    }
    KeyM_InstallRamSlot(pCfg, key);
    ++KeyM_Stats.Updates;
    return E_OK;
}

Std_ReturnType KeyM_UpdateKey(uint32 keyId)
{
    KeyM_KeySlotType *slot;
    uint8 checksum;

    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_UPDATE_KEY, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((KeyM_Initialized == FALSE) || (KeyM_Keys[keyId].provisioned == FALSE) ||
        (KeyM_Keys[keyId].loaded == FALSE)) {
        KeyM_Keys[keyId].status = KEYM_STATUS_INVALID;
        return E_NOT_OK;
    }

    slot = &KeyM_Keys[keyId];
    checksum = KeyM_ComputeChecksum(slot->data, KEYM_KEY_LEN);
    if (checksum != slot->checksum) {
        slot->status = KEYM_STATUS_INVALID;
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_UPDATE_KEY,
                       BSW_E_INTERNAL);
        return E_NOT_OK;
    }

    slot->status = KEYM_STATUS_VALID;
    return E_OK;
}

Std_ReturnType KeyM_GetKeyStatus(uint32 keyId, uint8 *status)
{
    if (status == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_KEY_STATUS,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_KEY_STATUS,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    if ((KeyM_Initialized == FALSE) || (KeyM_Keys[keyId].loaded == FALSE)) {
        *status = KEYM_STATUS_INVALID;
    } else {
        *status = KeyM_Keys[keyId].status;
    }
    return E_OK;
}

Std_ReturnType KeyM_GetKeyConfig(uint32 keyId, KeyM_KeyConfigType *pConfig)
{
    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_CONFIG,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_CONFIG, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    *pConfig = KeyM_KeyConfig[keyId];
    return E_OK;
}

Std_ReturnType KeyM_LoadKey(uint32 keyId, uint8 requesterServiceId)
{
    const KeyM_KeyConfigType *pCfg;
    KeyM_KeySlotType *slot;
    uint8 keyMaterial[KEYM_KEY_LEN];

    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_LOAD_KEY, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (KeyM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_LOAD_KEY,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (requesterServiceId >= 8U) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_LOAD_KEY,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    pCfg = &KeyM_KeyConfig[keyId];
    if ((pCfg->accessMask & (uint8)(1U << requesterServiceId)) == 0U) {
        ++KeyM_Stats.AccessDenied;
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_LOAD_KEY,
                       BSW_E_ACCESS_DENIED);
        return E_NOT_OK;
    }
    slot = &KeyM_Keys[pCfg->ramSlotIdx];
    if ((slot->loaded == TRUE) && (slot->status == KEYM_STATUS_VALID)) {
        return E_OK;
    }
    if (KeyM_LoadInternal(keyId, keyMaterial) != E_OK) {
        KeyM_SecureZero(keyMaterial, KEYM_KEY_LEN);
        return E_NOT_OK;
    }
    KeyM_InstallRamSlot(pCfg, keyMaterial);
    KeyM_SecureZero(keyMaterial, KEYM_KEY_LEN);
    ++KeyM_Stats.Loads;
    return E_OK;
}

Std_ReturnType KeyM_UnloadKey(uint32 keyId)
{
    const KeyM_KeyConfigType *pCfg;

    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_UNLOAD_KEY, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (KeyM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_UNLOAD_KEY,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    pCfg = &KeyM_KeyConfig[keyId];
    KeyM_ClearRamSlot(&KeyM_Keys[pCfg->ramSlotIdx],
                      KeyM_Keys[pCfg->ramSlotIdx].provisioned);
    ++KeyM_Stats.Unloads;
    return E_OK;
}

Std_ReturnType KeyM_ReplaceKey(uint32 keyId, const uint8 *pNewKey,
                               uint32 keyLength)
{
    const KeyM_KeyConfigType *pCfg;
    uint32 generation = 0UL;

    if (pNewKey == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_REPLACE_KEY,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_REPLACE_KEY,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (keyLength != KEYM_KEY_LEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_REPLACE_KEY,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (KeyM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_REPLACE_KEY,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    pCfg = &KeyM_KeyConfig[keyId];
    if ((pCfg->writeOnce == TRUE) && (KeyM_StorageExists(pCfg) == TRUE)) {
        ++KeyM_Stats.AccessDenied;
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_REPLACE_KEY,
                       BSW_E_ACCESS_DENIED);
        return E_NOT_OK;
    }
    if (KeyM_WriteImageAtomic(pCfg, pNewKey, &generation) != E_OK) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_REPLACE_KEY,
                       BSW_E_INTERNAL);
        return E_NOT_OK;
    }
    KeyM_InstallRamSlot(pCfg, pNewKey);
    ++KeyM_Stats.Updates;
    return E_OK;
}

Std_ReturnType KeyM_DeriveKey(uint32 rootKeyId, uint32 derivedKeyId,
                              const uint8 *pSeed, uint8 seedLength)
{
    const KeyM_KeyConfigType *pRootCfg;
    const KeyM_KeyConfigType *pDerivedCfg;
    uint8 rootKey[KEYM_KEY_LEN];
    uint8 derivedKey[KEYM_KEY_LEN];
    uint32 generation = 0UL;

    if ((pSeed == NULL_PTR) && (seedLength != 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_DERIVE_KEY,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((KeyM_IsValidId(rootKeyId) == FALSE) ||
        (KeyM_IsValidId(derivedKeyId) == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_DERIVE_KEY, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((KeyM_Initialized == FALSE) || (rootKeyId == derivedKeyId)) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_DERIVE_KEY,
                       (KeyM_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                   : BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }

    pRootCfg = &KeyM_KeyConfig[rootKeyId];
    pDerivedCfg = &KeyM_KeyConfig[derivedKeyId];
    if ((pDerivedCfg->writeOnce == TRUE) &&
        (KeyM_StorageExists(pDerivedCfg) == TRUE)) {
        ++KeyM_Stats.AccessDenied;
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_DERIVE_KEY,
                       BSW_E_ACCESS_DENIED);
        return E_NOT_OK;
    }

    if ((KeyM_Keys[pRootCfg->ramSlotIdx].loaded == TRUE) &&
        (KeyM_Keys[pRootCfg->ramSlotIdx].status == KEYM_STATUS_VALID)) {
        KeyM_MemCopy(rootKey, KeyM_Keys[pRootCfg->ramSlotIdx].data,
                     KEYM_KEY_LEN);
    } else if (KeyM_LoadInternal(rootKeyId, rootKey) != E_OK) {
        KeyM_SecureZero(rootKey, KEYM_KEY_LEN);
        return E_NOT_OK;
    } else {
        /* 已从 NV 加载根密钥。 */
    }

    Crypto_Aes128CmacRaw(rootKey, pSeed, (uint32)seedLength, derivedKey);
    if (KeyM_WriteImageAtomic(pDerivedCfg, derivedKey, &generation) != E_OK) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_DERIVE_KEY,
                       BSW_E_INTERNAL);
        KeyM_SecureZero(rootKey, KEYM_KEY_LEN);
        KeyM_SecureZero(derivedKey, KEYM_KEY_LEN);
        return E_NOT_OK;
    }
    KeyM_InstallRamSlot(pDerivedCfg, derivedKey);
    ++KeyM_Stats.Derives;
    KeyM_SecureZero(rootKey, KEYM_KEY_LEN);
    KeyM_SecureZero(derivedKey, KEYM_KEY_LEN);
    return E_OK;
}

Std_ReturnType KeyM_EraseKey(uint32 keyId)
{
    const KeyM_KeyConfigType *pCfg;
    uint8 garbage[KEYM_NV_BLOCK_SIZE];
    uint8 bank;
    boolean failed = FALSE;

    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_ERASE_KEY, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (KeyM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_ERASE_KEY,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    pCfg = &KeyM_KeyConfig[keyId];

    KeyM_RandomFill(garbage, KEYM_NV_BLOCK_SIZE);
    for (bank = 0U; bank < KEYM_NV_BANKS; ++bank) {
        if (KeyM_Hal_WriteBlock((uint16)(pCfg->nvmBlockId + bank), garbage,
                                KEYM_NV_BLOCK_SIZE) != E_OK) {
            failed = TRUE;
        }
    }
    KeyM_RandomFill(garbage, KEYM_NV_BLOCK_SIZE);
    KeyM_SecureZero(garbage, KEYM_NV_BLOCK_SIZE);
    KeyM_ClearRamSlot(&KeyM_Keys[pCfg->ramSlotIdx], FALSE);
    ++KeyM_Stats.Erases;
    if (failed == TRUE) {
        ++KeyM_Stats.StorageFailures;
        return E_NOT_OK;
    }
    return E_OK;
}

void KeyM_MainFunction(void)
{
    uint32 keyId;

    if (KeyM_Initialized == FALSE) {
        return;
    }
    for (keyId = 0U; keyId < KEYM_NUM_KEYS; ++keyId) {
        KeyM_KeySlotType *slot = &KeyM_Keys[keyId];

        if ((slot->loaded == TRUE) && (slot->status == KEYM_STATUS_VALID)) {
            if (KeyM_ComputeChecksum(slot->data, KEYM_KEY_LEN) !=
                slot->checksum) {
                slot->status = KEYM_STATUS_INVALID;
                slot->loaded = FALSE;
                ++KeyM_Stats.VerifyFailures;
                BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_MAIN_FUNCTION,
                               BSW_E_INTERNAL);
            }
        }
    }
}

Std_ReturnType KeyM_GetStatistics(KeyM_StatisticsType *pStatistics)
{
    if (pStatistics == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_STATISTICS,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *pStatistics = KeyM_Stats;
    return E_OK;
}

void KeyM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }

    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_KEYM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
