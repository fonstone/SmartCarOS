/**
 * @file    KeyM.c
 * @brief   KeyM 实现：静态密钥槽 + 校验和保护。
 */

#include "KeyM.h"
#include "Det.h"

/** @brief 密钥校验多项式（CRC-8/SAE-J1850 简化形式，仅用于完整性检测）。 */
#define KEYM_CRC_POLY           ((uint8)0x1DU)
#define KEYM_CRC_INIT           ((uint8)0xFFU)

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief 单个密钥槽。 */
typedef struct KeyM_KeySlotType_tag {
    uint8   data[KEYM_KEY_LEN];
    uint8   checksum;
    uint8   status;
    boolean provisioned;
} KeyM_KeySlotType;

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static KeyM_KeySlotType KeyM_Keys[KEYM_NUM_KEYS];
static boolean KeyM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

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

/*==============================================================================
 * 公开接口
 *============================================================================*/

void KeyM_Init(void)
{
    uint32 keyId;
    uint32 i;

    for (keyId = 0U; keyId < KEYM_NUM_KEYS; ++keyId) {
        for (i = 0U; i < KEYM_KEY_LEN; ++i) {
            KeyM_Keys[keyId].data[i] = 0U;
        }
        KeyM_Keys[keyId].checksum = 0U;
        KeyM_Keys[keyId].status = KEYM_STATUS_INVALID;
        KeyM_Keys[keyId].provisioned = FALSE;
    }
    KeyM_Initialized = TRUE;
}

Std_ReturnType KeyM_GetKey(uint32 keyId, uint8 *key, uint32 *keyLength)
{
    uint32 i;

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
    if ((KeyM_Initialized == FALSE) ||
        (KeyM_Keys[keyId].status != KEYM_STATUS_VALID)) {
        return E_NOT_OK;
    }

    for (i = 0U; i < KEYM_KEY_LEN; ++i) {
        key[i] = KeyM_Keys[keyId].data[i];
    }
    *keyLength = KEYM_KEY_LEN;
    return E_OK;
}

Std_ReturnType KeyM_SetKey(uint32 keyId, const uint8 *key, uint32 keyLength)
{
    uint32 i;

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

    for (i = 0U; i < KEYM_KEY_LEN; ++i) {
        KeyM_Keys[keyId].data[i] = key[i];
    }
    KeyM_Keys[keyId].checksum = KeyM_ComputeChecksum(key, KEYM_KEY_LEN);
    KeyM_Keys[keyId].status = KEYM_STATUS_VALID;
    KeyM_Keys[keyId].provisioned = TRUE;
    return E_OK;
}

Std_ReturnType KeyM_UpdateKey(uint32 keyId)
{
    uint8 checksum;

    if (KeyM_IsValidId(keyId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_UPDATE_KEY, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (KeyM_Keys[keyId].provisioned == FALSE) {
        KeyM_Keys[keyId].status = KEYM_STATUS_INVALID;
        return E_NOT_OK;
    }

    checksum = KeyM_ComputeChecksum(KeyM_Keys[keyId].data, KEYM_KEY_LEN);
    if (checksum != KeyM_Keys[keyId].checksum) {
        KeyM_Keys[keyId].status = KEYM_STATUS_INVALID;
        BSW_DET_REPORT(BSW_MODULE_ID_KEYM, KEYM_API_UPDATE_KEY,
                       BSW_E_INTERNAL);
        return E_NOT_OK;
    }

    KeyM_Keys[keyId].status = KEYM_STATUS_VALID;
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

    *status = (KeyM_Initialized == FALSE) ? KEYM_STATUS_INVALID
                                          : KeyM_Keys[keyId].status;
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
