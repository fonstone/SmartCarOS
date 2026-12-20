/**
 * @file    E2E.c
 * @brief   E2E 实现：Profile 01/02（CRC8/CRC16）、03（CRC32）、05（CMAC16）
 *          与状态化计数器/lost 状态机。
 */

#include "E2E.h"
#include "Det.h"

#define E2E_CRC8_POLY           ((uint8)0x1DU)
#define E2E_CRC16_POLY          ((uint16)0x1021U)
#define E2E_CRC32_POLY          ((uint32)0xEDB88320UL)
#define E2E_CRC8_INIT           ((uint8)0xFFU)
#define E2E_CRC16_INIT          ((uint16)0xFFFFU)
#define E2E_CRC32_INIT          ((uint32)0xFFFFFFFFUL)
#define E2E_COUNTER_MASK        ((uint8)0x0FU)
#define E2E_COUNTER_MODULO      ((uint8)16U)
#define E2E_PROFILE05_MAC_LEN   ((uint8)16U)

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief 单个 E2E 实例的运行状态。 */
typedef struct E2E_StateType_tag {
    uint32  txCounter;
    uint32  rxCounter;
    uint32  lostCnt;
    boolean rxInitialized;
    boolean okState;
} E2E_StateType;

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static boolean E2E_Initialized;
static E2E_ConfigType E2E_ConfigTable[BSW_CFG_E2E_MAX_PROFILE];
static E2E_StateType E2E_StateTable[BSW_CFG_E2E_MAX_PROFILE];
static uint8 E2E_WorkBuffer[BSW_CFG_E2E_MAX_FRAME_LEN];

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  置零缓冲区。
 */
static void E2E_MemZero(uint8 *dst, uint32 length)
{
    uint32 i;

    for (i = 0U; i < length; ++i) {
        dst[i] = 0U;
    }
}

/**
 * @brief  常数时间比较（Profile 05 CMAC）。
 */
static boolean E2E_ConstantTimeEqual(const uint8 *left, const uint8 *right,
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
 * @brief  读取 16/32 位大端值。
 */
static uint32 E2E_ReadU16(const uint8 *src)
{
    return ((uint32)src[0] << 8U) | (uint32)src[1];
}

static uint32 E2E_ReadU32(const uint8 *src)
{
    return ((uint32)src[0] << 24U) |
           ((uint32)src[1] << 16U) |
           ((uint32)src[2] << 8U) |
           (uint32)src[3];
}

static void E2E_WriteU16(uint8 *dst, uint32 value)
{
    dst[0] = (uint8)(value >> 8U);
    dst[1] = (uint8)value;
}

static void E2E_WriteU32(uint8 *dst, uint32 value)
{
    dst[0] = (uint8)(value >> 24U);
    dst[1] = (uint8)(value >> 16U);
    dst[2] = (uint8)(value >> 8U);
    dst[3] = (uint8)value;
}

/**
 * @brief  Profile 对应的计数器掩码。
 */
static uint32 E2E_ProfileMask(uint8 profile)
{
    if (profile == E2E_PROFILE_03) {
        return 0xFFFFFFFFUL;
    }
    if (profile == E2E_PROFILE_05) {
        return 0xFFFFUL;
    }
    return 0x0FUL;
}

/**
 * @brief  Profile 对应的头部长度；未知 Profile 返回 0。
 */
static uint16 E2E_ProfileHeaderLen(uint8 profile)
{
    if (profile == E2E_PROFILE_01) {
        return E2E_PROFILE01_HEADER_LEN;
    }
    if (profile == E2E_PROFILE_02) {
        return E2E_PROFILE02_HEADER_LEN;
    }
    if (profile == E2E_PROFILE_03) {
        return E2E_PROFILE03_HEADER_LEN;
    }
    if (profile == E2E_PROFILE_05) {
        return E2E_PROFILE05_HEADER_LEN;
    }
    return 0U;
}

/**
 * @brief  CRC-8 单字节更新（poly 0 使用 SAE-J1850 默认 0x1D）。
 */
static uint8 E2E_Crc8Update(uint8 crc, uint8 byte, uint8 poly)
{
    uint8 i;

    if (poly == 0U) {
        poly = E2E_CRC8_POLY;
    }
    crc = (uint8)(crc ^ byte);
    for (i = 0U; i < 8U; ++i) {
        if ((crc & 0x80U) != 0U) {
            crc = (uint8)((uint8)(crc << 1U) ^ poly);
        } else {
            crc = (uint8)(crc << 1U);
        }
    }
    return crc;
}

/**
 * @brief  CRC-16 单字节更新（poly 0 使用 CCITT-FALSE 默认 0x1021）。
 */
static uint16 E2E_Crc16Update(uint16 crc, uint8 byte, uint16 poly)
{
    uint8 i;

    if (poly == 0U) {
        poly = E2E_CRC16_POLY;
    }
    crc = (uint16)(crc ^ ((uint16)byte << 8U));
    for (i = 0U; i < 8U; ++i) {
        if ((crc & 0x8000U) != 0U) {
            crc = (uint16)((uint16)(crc << 1U) ^ poly);
        } else {
            crc = (uint16)(crc << 1U);
        }
    }
    return crc;
}

/**
 * @brief  CRC-32 单字节更新（反射多项式，poly 0 使用 0xEDB88320）。
 */
static uint32 E2E_Crc32Update(uint32 crc, uint8 byte, uint32 poly)
{
    uint8 i;

    if (poly == 0UL) {
        poly = E2E_CRC32_POLY;
    }
    crc = (uint32)(crc ^ (uint32)byte);
    for (i = 0U; i < 8U; ++i) {
        if ((crc & 0x01UL) != 0UL) {
            crc = (uint32)((crc >> 1U) ^ poly);
        } else {
            crc = (uint32)(crc >> 1U);
        }
    }
    return crc;
}

/**
 * @brief  Profile 01 CRC：覆盖 byte1 与 byte3..n，byte0 计数器清零、CRC 清零。
 */
static uint8 E2E_ComputeCrc8(const uint8 *data, uint16 length, uint32 crcPoly)
{
    uint8 crc = E2E_CRC8_INIT;
    uint8 poly = (crcPoly == 0UL) ? E2E_CRC8_POLY : (uint8)crcPoly;
    uint16 i;

    crc = E2E_Crc8Update(crc, (uint8)(data[0] & 0xF0U), poly);
    for (i = 1U; i < length; ++i) {
        uint8 byte = (i == 2U) ? 0U : data[i];

        crc = E2E_Crc8Update(crc, byte, poly);
    }
    return (uint8)(crc ^ 0xFFU);
}

/**
 * @brief  Profile 02 CRC：覆盖 byte1 与 byte4..n，byte0 计数器清零、CRC 清零。
 */
static uint16 E2E_ComputeCrc16(const uint8 *data, uint16 length, uint32 crcPoly)
{
    uint16 crc = E2E_CRC16_INIT;
    uint16 poly = (crcPoly == 0UL) ? E2E_CRC16_POLY : (uint16)crcPoly;
    uint16 i;

    crc = E2E_Crc16Update(crc, (uint8)(data[0] & 0xF0U), poly);
    for (i = 1U; i < length; ++i) {
        uint8 byte = ((i == 2U) || (i == 3U)) ? 0U : data[i];

        crc = E2E_Crc16Update(crc, byte, poly);
    }
    return crc;
}

/**
 * @brief  Profile 03 CRC32：DataID + 载荷，计数器与 CRC 字节按 0 处理。
 */
static uint32 E2E_ComputeCrc32(const uint8 *data, uint16 length, uint32 crcPoly)
{
    uint32 crc = E2E_CRC32_INIT;
    uint32 poly = (crcPoly == 0UL) ? E2E_CRC32_POLY : crcPoly;
    uint16 i;

    for (i = 0U; i < length; ++i) {
        uint8 byte = ((i >= 2U) && (i <= 9U)) ? 0U : data[i];

        crc = E2E_Crc32Update(crc, byte, poly);
    }
    return (uint32)(crc ^ 0xFFFFFFFFUL);
}

/**
 * @brief  写入 Data ID 与计数器（Profile 01/02 12 位 DataID + 4 位计数器）。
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
 * @brief  计数器比较并推进期望值（旧 API 期望下一个计数值模型）。
 */
static E2E_StatusType E2E_EvaluateCounterMask(uint32 received,
                                              uint32 *expected, uint32 mask)
{
    uint32 distance = (received - *expected) & mask;

    if (distance == 0UL) {
        *expected = (received + 1UL) & mask;
        return E2E_STATUS_OK;
    }
    if (distance == mask) {
        /* 与上一帧相同：重复帧，不推进期望值。 */
        return E2E_STATUS_REPEATED;
    }

    *expected = (received + 1UL) & mask;
    return E2E_STATUS_WRONGSEQUENCE;
}

/**
 * @brief  校验帧结构、DataID、CRC/CMAC 并提取计数器（状态不敏感）。
 */
static E2E_StatusType E2E_VerifyFrame(uint8 profile, const uint8 *data,
                                      uint16 length, uint32 crcPoly,
                                      uint32 *pCounter)
{
    if (profile == E2E_PROFILE_01) {
        uint8 crc;

        if (length < E2E_PROFILE01_HEADER_LEN) {
            return E2E_STATUS_ERROR;
        }
        if (E2E_ReadDataId(data) != E2E_DATA_ID_PROFILE01) {
            return E2E_STATUS_ERROR;
        }
        crc = E2E_ComputeCrc8(data, length, crcPoly);
        if (crc != data[2]) {
            return E2E_STATUS_ERROR;
        }
        *pCounter = (uint32)(data[0] & E2E_COUNTER_MASK);
        return E2E_STATUS_OK;
    }

    if (profile == E2E_PROFILE_02) {
        uint16 crc;
        uint16 received;

        if (length < E2E_PROFILE02_HEADER_LEN) {
            return E2E_STATUS_ERROR;
        }
        if (E2E_ReadDataId(data) != E2E_DATA_ID_PROFILE02) {
            return E2E_STATUS_ERROR;
        }
        crc = E2E_ComputeCrc16(data, length, crcPoly);
        received = (uint16)E2E_ReadU16(&data[2]);
        if (crc != received) {
            return E2E_STATUS_ERROR;
        }
        *pCounter = (uint32)(data[0] & E2E_COUNTER_MASK);
        return E2E_STATUS_OK;
    }

    if (profile == E2E_PROFILE_03) {
        uint32 crc;
        uint32 received;

        if (length < E2E_PROFILE03_HEADER_LEN) {
            return E2E_STATUS_ERROR;
        }
        if (E2E_ReadU16(&data[0]) != E2E_DATA_ID_PROFILE03) {
            return E2E_STATUS_ERROR;
        }
        crc = E2E_ComputeCrc32(data, length, crcPoly);
        received = E2E_ReadU32(&data[6]);
        if (crc != received) {
            return E2E_STATUS_ERROR;
        }
        *pCounter = E2E_ReadU32(&data[2]);
        return E2E_STATUS_OK;
    }

    if (profile == E2E_PROFILE_05) {
        uint8 mac[E2E_PROFILE05_MAC_LEN];
        uint16 i;
        Std_ReturnType result;

        if (length < E2E_PROFILE05_HEADER_LEN) {
            return E2E_STATUS_ERROR;
        }
        if (E2E_ReadU16(&data[0]) != E2E_DATA_ID_PROFILE05) {
            return E2E_STATUS_ERROR;
        }
        for (i = 0U; i < length; ++i) {
            E2E_WorkBuffer[i] = data[i];
        }
        for (i = 4U; i < (uint16)E2E_PROFILE05_HEADER_LEN; ++i) {
            E2E_WorkBuffer[i] = 0U;
        }
        result = Csm_GenerateMac(E2E_PROFILE05_MAC_SERVICE, E2E_WorkBuffer,
                                 (uint32)length, mac);
        E2E_MemZero(E2E_WorkBuffer, (uint32)length);
        if (result != E_OK) {
            E2E_MemZero(mac, E2E_PROFILE05_MAC_LEN);
            return E2E_STATUS_ERROR;
        }
        if (E2E_ConstantTimeEqual(mac, &data[4],
                                  E2E_PROFILE05_MAC_LEN) == FALSE) {
            E2E_MemZero(mac, E2E_PROFILE05_MAC_LEN);
            return E2E_STATUS_ERROR;
        }
        E2E_MemZero(mac, E2E_PROFILE05_MAC_LEN);
        *pCounter = E2E_ReadU16(&data[2]);
        return E2E_STATUS_OK;
    }

    return E2E_STATUS_ERROR;
}

/**
 * @brief  写入 E2E 保护头/CRC/MAC（内部核心，参数由调用方校验）。
 */
static Std_ReturnType E2E_ProtectInternal(uint8 profile, uint8 *data,
                                          uint16 length, uint32 *counter,
                                          uint32 crcPoly, uint8 apiId)
{
    uint32 ctr = *counter;
    uint16 minLen;

    if (length > (uint16)BSW_CFG_E2E_MAX_FRAME_LEN) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, apiId, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    minLen = E2E_ProfileHeaderLen(profile);
    if (minLen == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, apiId, BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    if (length < minLen) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, apiId, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    if (profile == E2E_PROFILE_01) {
        uint8 crc;

        E2E_WriteHeaderLow(data, E2E_DATA_ID_PROFILE01,
                           (uint8)(ctr & E2E_COUNTER_MASK));
        crc = E2E_ComputeCrc8(data, length, crcPoly);
        data[2] = crc;
        *counter = (ctr + 1UL) & 0x0FUL;
        return E_OK;
    }
    if (profile == E2E_PROFILE_02) {
        uint16 crc;

        E2E_WriteHeaderLow(data, E2E_DATA_ID_PROFILE02,
                           (uint8)(ctr & E2E_COUNTER_MASK));
        crc = E2E_ComputeCrc16(data, length, crcPoly);
        data[2] = (uint8)(crc >> 8U);
        data[3] = (uint8)(crc & 0x00FFU);
        *counter = (ctr + 1UL) & 0x0FUL;
        return E_OK;
    }
    if (profile == E2E_PROFILE_03) {
        uint32 crc;

        E2E_WriteU16(&data[0], E2E_DATA_ID_PROFILE03);
        E2E_WriteU32(&data[2], ctr);
        crc = E2E_ComputeCrc32(data, length, crcPoly);
        E2E_WriteU32(&data[6], crc);
        *counter = ctr + 1UL;
        return E_OK;
    }

    {
        uint8 mac[E2E_PROFILE05_MAC_LEN];
        uint16 i;
        Std_ReturnType result;

        E2E_WriteU16(&data[0], E2E_DATA_ID_PROFILE05);
        E2E_WriteU16(&data[2], ctr & 0xFFFFUL);
        for (i = 0U; i < length; ++i) {
            E2E_WorkBuffer[i] = data[i];
        }
        for (i = 4U; i < (uint16)E2E_PROFILE05_HEADER_LEN; ++i) {
            E2E_WorkBuffer[i] = 0U;
        }
        result = Csm_GenerateMac(E2E_PROFILE05_MAC_SERVICE, E2E_WorkBuffer,
                                 (uint32)length, mac);
        E2E_MemZero(E2E_WorkBuffer, (uint32)length);
        if (result != E_OK) {
            E2E_MemZero(mac, E2E_PROFILE05_MAC_LEN);
            BSW_DET_REPORT(BSW_MODULE_ID_E2E, apiId, BSW_E_INTERNAL);
            return E_NOT_OK;
        }
        for (i = 0U; i < E2E_PROFILE05_MAC_LEN; ++i) {
            data[4U + i] = mac[i];
        }
        E2E_MemZero(mac, E2E_PROFILE05_MAC_LEN);
        *counter = (ctr + 1UL) & 0xFFFFUL;
        return E_OK;
    }
}

/**
 * @brief  校验 E2E 帧并更新期望计数器（内部核心）。
 */
static Std_ReturnType E2E_CheckInternal(uint8 profile, const uint8 *data,
                                        uint16 length, uint32 *counter,
                                        uint8 *status, uint32 crcPoly,
                                        uint8 apiId)
{
    uint32 receivedCounter = 0U;
    E2E_StatusType verify;

    if (length > (uint16)BSW_CFG_E2E_MAX_FRAME_LEN) {
        *status = E2E_STATUS_ERROR;
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, apiId, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (E2E_ProfileHeaderLen(profile) == 0U) {
        *status = E2E_STATUS_ERROR;
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, apiId, BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }

    verify = E2E_VerifyFrame(profile, data, length, crcPoly, &receivedCounter);
    if (verify != E2E_STATUS_OK) {
        *status = E2E_STATUS_ERROR;
        return E_NOT_OK;
    }
    *status = (uint8)E2E_EvaluateCounterMask(receivedCounter, counter,
                                             E2E_ProfileMask(profile));
    return E_OK;
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void E2E_Init(void)
{
    uint8 i;

    for (i = 0U; i < (uint8)BSW_CFG_E2E_MAX_PROFILE; ++i) {
        E2E_ConfigTable[i].profile = E2E_PROFILE_01;
        E2E_ConfigTable[i].dataLen = 8U;
        E2E_ConfigTable[i].maxLostCnt = 3U;
        E2E_ConfigTable[i].crcPoly = 0UL;
        E2E_StateTable[i].txCounter = 0UL;
        E2E_StateTable[i].rxCounter = 0UL;
        E2E_StateTable[i].lostCnt = 0UL;
        E2E_StateTable[i].rxInitialized = FALSE;
        E2E_StateTable[i].okState = FALSE;
    }
    E2E_MemZero(E2E_WorkBuffer, (uint32)BSW_CFG_E2E_MAX_FRAME_LEN);
    E2E_Initialized = TRUE;
}

Std_ReturnType E2E_Protect(uint8 profile, uint8 *data, uint16 length,
                           uint8 *counter)
{
    uint32 ctr;
    Std_ReturnType result;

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

    ctr = (uint32)(*counter);
    result = E2E_ProtectInternal(profile, data, length, &ctr, 0UL,
                                 E2E_API_PROTECT);
    if (result == E_OK) {
        if (profile == E2E_PROFILE_03) {
            *counter = (uint8)ctr;
        } else if (profile == E2E_PROFILE_05) {
            *counter = (uint8)(ctr & 0xFFUL);
        } else {
            *counter = (uint8)(ctr & 0x0FUL);
        }
    }
    return result;
}

Std_ReturnType E2E_Check(uint8 profile, const uint8 *data, uint16 length,
                         uint8 *counter, uint8 *status)
{
    uint32 expected;
    Std_ReturnType result;

    if ((data == NULL_PTR) || (counter == NULL_PTR) || (status == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (E2E_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    expected = (uint32)(*counter);
    result = E2E_CheckInternal(profile, data, length, &expected, status, 0UL,
                               E2E_API_CHECK);
    if (result == E_OK) {
        if (profile == E2E_PROFILE_03) {
            *counter = (uint8)expected;
        } else if (profile == E2E_PROFILE_05) {
            *counter = (uint8)(expected & 0xFFUL);
        } else {
            *counter = (uint8)(expected & 0x0FUL);
        }
    }
    return result;
}

Std_ReturnType E2E_ProtectEx(uint8 profile, uint8 *data, uint16 length,
                             uint32 *counter)
{
    if ((data == NULL_PTR) || (counter == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT_EX,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (E2E_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT_EX,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    return E2E_ProtectInternal(profile, data, length, counter, 0UL,
                               E2E_API_PROTECT_EX);
}

Std_ReturnType E2E_CheckEx(uint8 profile, const uint8 *data, uint16 length,
                           uint32 *counter, uint8 *status)
{
    if ((data == NULL_PTR) || (counter == NULL_PTR) || (status == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK_EX,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (E2E_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK_EX,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    return E2E_CheckInternal(profile, data, length, counter, status, 0UL,
                             E2E_API_CHECK_EX);
}

Std_ReturnType E2E_SetConfig(uint8 e2eId, const E2E_ConfigType *pConfig)
{
    uint16 headerLen;

    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_SET_CONFIG,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (E2E_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_SET_CONFIG,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (e2eId >= (uint8)BSW_CFG_E2E_MAX_PROFILE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_SET_CONFIG, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    headerLen = E2E_ProfileHeaderLen(pConfig->profile);
    if ((headerLen == 0U) || (pConfig->dataLen < headerLen) ||
        (pConfig->dataLen > (uint16)BSW_CFG_E2E_MAX_FRAME_LEN)) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_SET_CONFIG,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    E2E_ConfigTable[e2eId] = *pConfig;
    E2E_StateTable[e2eId].txCounter = 0UL;
    E2E_StateTable[e2eId].rxCounter = 0UL;
    E2E_StateTable[e2eId].lostCnt = 0UL;
    E2E_StateTable[e2eId].rxInitialized = FALSE;
    E2E_StateTable[e2eId].okState = FALSE;
    return E_OK;
}

Std_ReturnType E2E_GetConfig(uint8 e2eId, E2E_ConfigType *pConfig)
{
    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_GET_CONFIG,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (E2E_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_GET_CONFIG,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (e2eId >= (uint8)BSW_CFG_E2E_MAX_PROFILE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_GET_CONFIG, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    *pConfig = E2E_ConfigTable[e2eId];
    return E_OK;
}

Std_ReturnType E2E_ProtectState(uint8 e2eId, uint8 *pData)
{
    E2E_ConfigType *cfg;
    E2E_StateType *state;

    if (pData == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT_STATE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (E2E_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT_STATE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (e2eId >= (uint8)BSW_CFG_E2E_MAX_PROFILE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT_STATE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    cfg = &E2E_ConfigTable[e2eId];
    state = &E2E_StateTable[e2eId];
    if (E2E_ProfileHeaderLen(cfg->profile) == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_PROTECT_STATE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    return E2E_ProtectInternal(cfg->profile, pData, cfg->dataLen,
                               &state->txCounter, cfg->crcPoly,
                               E2E_API_PROTECT_STATE);
}

E2E_CheckStatusType E2E_CheckState(uint8 e2eId, const uint8 *pData)
{
    E2E_ConfigType *cfg;
    E2E_StateType *state;
    uint32 receivedCounter = 0U;
    uint32 mask;
    uint32 delta;
    E2E_StatusType verify;

    if (pData == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK_STATE,
                       BSW_E_PARAM_POINTER);
        return E2E_STATUS_ERROR;
    }
    if (E2E_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK_STATE,
                       BSW_E_PARAM_UNINIT);
        return E2E_STATUS_ERROR;
    }
    if (e2eId >= (uint8)BSW_CFG_E2E_MAX_PROFILE) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK_STATE,
                       BSW_E_PARAM_ID);
        return E2E_STATUS_ERROR;
    }
    cfg = &E2E_ConfigTable[e2eId];
    state = &E2E_StateTable[e2eId];
    if ((E2E_ProfileHeaderLen(cfg->profile) == 0U) ||
        (cfg->dataLen > (uint16)BSW_CFG_E2E_MAX_FRAME_LEN)) {
        BSW_DET_REPORT(BSW_MODULE_ID_E2E, E2E_API_CHECK_STATE,
                       BSW_E_PARAM_CONFIG);
        return E2E_STATUS_ERROR;
    }

    verify = E2E_VerifyFrame(cfg->profile, pData, cfg->dataLen, cfg->crcPoly,
                             &receivedCounter);
    if (verify != E2E_STATUS_OK) {
        state->okState = FALSE;
        return E2E_STATUS_ERROR;
    }

    mask = E2E_ProfileMask(cfg->profile);
    if (state->rxInitialized == FALSE) {
        state->rxInitialized = TRUE;
        state->rxCounter = receivedCounter & mask;
        state->lostCnt = 0UL;
        state->okState = TRUE;
        return E2E_STATUS_OK;
    }

    delta = (receivedCounter - state->rxCounter) & mask;
    if (delta == 0UL) {
        return E2E_STATUS_REPEATED;
    }
    if (delta > (uint32)cfg->maxLostCnt) {
        state->lostCnt += delta;
        state->okState = FALSE;
        return E2E_STATUS_LOST;
    }
    state->rxCounter = receivedCounter & mask;
    state->lostCnt = 0UL;
    state->okState = TRUE;
    return E2E_STATUS_OK;
}

boolean E2E_GetOkState(uint8 e2eId)
{
    if ((E2E_Initialized == FALSE) ||
        (e2eId >= (uint8)BSW_CFG_E2E_MAX_PROFILE)) {
        return FALSE;
    }
    return E2E_StateTable[e2eId].okState;
}

uint32 E2E_GetLostCount(uint8 e2eId)
{
    if ((E2E_Initialized == FALSE) ||
        (e2eId >= (uint8)BSW_CFG_E2E_MAX_PROFILE)) {
        return 0UL;
    }
    return E2E_StateTable[e2eId].lostCnt;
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
