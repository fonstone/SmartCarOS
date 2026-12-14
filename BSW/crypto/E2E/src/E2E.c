/**
 * @file    E2E.c
 * @brief   E2E 实现：Profile 01（CRC-8 J1850）与 Profile 02（CRC-16 CCITT）。
 */

#include "E2E.h"
#include "Det.h"

#define E2E_CRC8_POLY           ((uint8)0x1DU)
#define E2E_CRC8_INIT           ((uint8)0xFFU)
#define E2E_CRC16_POLY          ((uint16)0x1021U)
#define E2E_CRC16_INIT          ((uint16)0xFFFFU)
#define E2E_COUNTER_MASK        ((uint8)0x0FU)
#define E2E_COUNTER_MODULO      ((uint8)16U)

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static boolean E2E_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  CRC-8/SAE-J1850 单字节更新。
 */
static uint8 E2E_Crc8Update(uint8 crc, uint8 byte)
{
    uint8 i;

    crc = (uint8)(crc ^ byte);
    for (i = 0U; i < 8U; ++i) {
        if ((crc & 0x80U) != 0U) {
            crc = (uint8)((uint8)(crc << 1U) ^ E2E_CRC8_POLY);
        } else {
            crc = (uint8)(crc << 1U);
        }
    }
    return crc;
}

/**
 * @brief  CRC-16/CCITT-FALSE 单字节更新。
 */
static uint16 E2E_Crc16Update(uint16 crc, uint8 byte)
{
    uint8 i;

    crc = (uint16)(crc ^ ((uint16)byte << 8U));
    for (i = 0U; i < 8U; ++i) {
        if ((crc & 0x8000U) != 0U) {
            crc = (uint16)((uint16)(crc << 1U) ^ E2E_CRC16_POLY);
        } else {
            crc = (uint16)(crc << 1U);
        }
    }
    return crc;
}

/**
 * @brief  Profile 01 CRC：覆盖 byte1 与 byte3..n，byte0 计数器清零。
 */
static uint8 E2E_ComputeCrc8(const uint8 *data, uint16 length)
{
    uint8 crc = E2E_CRC8_INIT;
    uint16 i;

    crc = E2E_Crc8Update(crc, (uint8)(data[0] & 0xF0U));
    for (i = 1U; i < length; ++i) {
        uint8 byte = (i == 2U) ? 0U : data[i];

        crc = E2E_Crc8Update(crc, byte);
    }
    return (uint8)(crc ^ 0xFFU);
}

/**
 * @brief  Profile 02 CRC：覆盖 byte1 与 byte4..n，byte0 计数器清零。
 */
static uint16 E2E_ComputeCrc16(const uint8 *data, uint16 length)
{
    uint16 crc = E2E_CRC16_INIT;
    uint16 i;

    crc = E2E_Crc16Update(crc, (uint8)(data[0] & 0xF0U));
    for (i = 1U; i < length; ++i) {
        uint8 byte = ((i == 2U) || (i == 3U)) ? 0U : data[i];

        crc = E2E_Crc16Update(crc, byte);
    }
    return crc;
}

/**
 * @brief  写入 Data ID 与计数器。
 */
static void E2E_WriteHeaderLow(uint8 *data, uint16 dataId, uint8 counter)
{
    data[0] = (uint8)((uint8)((dataId >> 8U) & 0x0FU) << 4U);
    data[1] = (uint8)(dataId & 0x00FFU);
    data[0] = (uint8)((data[0] & 0xF0U) | (uint8)(counter & E2E_COUNTER_MASK));
}

/**
 * @brief  从报文头还原 12 位 Data ID。
 */
static uint16 E2E_ReadDataId(const uint8 *data)
{
    return (uint16)(((uint16)(data[0] & 0xF0U) << 4U) | (uint16)data[1]);
}

/**
 * @brief  计数器比较并推进期望值。
 */
static E2E_StatusType E2E_EvaluateCounter(uint8 received, uint8 *expected)
{
    if (received == *expected) {
        *expected = (uint8)((received + 1U) % E2E_COUNTER_MODULO);
        return E2E_STATUS_OK;
    }
    if (received == (uint8)((*expected + E2E_COUNTER_MODULO - 1U) %
                            E2E_COUNTER_MODULO)) {
        /* 与上一帧相同：重复帧，不推进期望值。 */
        return E2E_STATUS_REPEATED;
    }

    *expected = (uint8)((received + 1U) % E2E_COUNTER_MODULO);
    return E2E_STATUS_WRONGSEQUENCE;
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void E2E_Init(void)
{
    E2E_Initialized = TRUE;
}

Std_ReturnType E2E_Protect(uint8 profile, uint8 *data, uint16 length,
                           uint8 *counter)
{
    if ((data == NULL_PTR) || (counter == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (E2E_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    if (profile == E2E_PROFILE_01) {
        uint8 crc;

        if (length < E2E_PROFILE01_HEADER_LEN) {
            BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT,
                           BSW_E_PARAM_LENGTH);
            return E_NOT_OK;
        }
        E2E_WriteHeaderLow(data, E2E_DATA_ID_PROFILE01, *counter);
        crc = E2E_ComputeCrc8(data, length);
        data[2] = crc;
        *counter = (uint8)((*counter + 1U) % E2E_COUNTER_MODULO);
        return E_OK;
    }

    if (profile == E2E_PROFILE_02) {
        uint16 crc;

        if (length < E2E_PROFILE02_HEADER_LEN) {
            BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT,
                           BSW_E_PARAM_LENGTH);
            return E_NOT_OK;
        }
        E2E_WriteHeaderLow(data, E2E_DATA_ID_PROFILE02, *counter);
        crc = E2E_ComputeCrc16(data, length);
        data[2] = (uint8)(crc >> 8U);
        data[3] = (uint8)(crc & 0x00FFU);
        *counter = (uint8)((*counter + 1U) % E2E_COUNTER_MODULO);
        return E_OK;
    }

    BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT, BSW_E_PARAM_CONFIG);
    return E_NOT_OK;
}

Std_ReturnType E2E_Check(uint8 profile, const uint8 *data, uint16 length,
                         uint8 *counter, uint8 *status)
{
    uint8 receivedCounter;

    if ((data == NULL_PTR) || (counter == NULL_PTR) || (status == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (E2E_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    if (profile == E2E_PROFILE_01) {
        if (length < E2E_PROFILE01_HEADER_LEN) {
            *status = E2E_STATUS_ERROR;
            return E_NOT_OK;
        }
        receivedCounter = (uint8)(data[0] & E2E_COUNTER_MASK);
        if (E2E_ReadDataId(data) != E2E_DATA_ID_PROFILE01) {
            *status = E2E_STATUS_ERROR;
            return E_NOT_OK;
        }
        if (E2E_ComputeCrc8(data, length) != data[2]) {
            *status = E2E_STATUS_ERROR;
            return E_NOT_OK;
        }
        *status = E2E_EvaluateCounter(receivedCounter, counter);
        return E_OK;
    }

    if (profile == E2E_PROFILE_02) {
        uint16 receivedCrc;

        if (length < E2E_PROFILE02_HEADER_LEN) {
            *status = E2E_STATUS_ERROR;
            return E_NOT_OK;
        }
        receivedCounter = (uint8)(data[0] & E2E_COUNTER_MASK);
        if (E2E_ReadDataId(data) != E2E_DATA_ID_PROFILE02) {
            *status = E2E_STATUS_ERROR;
            return E_NOT_OK;
        }
        receivedCrc = (uint16)(((uint16)data[2] << 8U) | (uint16)data[3]);
        if (E2E_ComputeCrc16(data, length) != receivedCrc) {
            *status = E2E_STATUS_ERROR;
            return E_NOT_OK;
        }
        *status = E2E_EvaluateCounter(receivedCounter, counter);
        return E_OK;
    }

    *status = E2E_STATUS_ERROR;
    BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK, BSW_E_PARAM_CONFIG);
    return E_NOT_OK;
}

void E2E_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }

    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_E2E;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
