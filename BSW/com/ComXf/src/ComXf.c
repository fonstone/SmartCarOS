/**
 * @file    ComXf.c
 * @brief   ComXf 实现：头 + 载荷 + CRC16-CCITT，以及线性/枚举转换。
 */

#include "ComXf.h"
#include "Det.h"

#define COMXF_CRC_INIT  ((uint16)0xFFFFU)
#define COMXF_CRC_POLY  ((uint16)0x1021U)
#define COMXF_S32_MAX   ((long long)2147483647LL)
#define COMXF_S32_MIN   ((-2147483647LL) - 1LL)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 ComXf_Counter;
static boolean ComXf_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

Std_ReturnType ComXf_Init(void)
{
    ComXf_Counter = 0U;
    ComXf_Initialized = TRUE;
    return E_OK;
}

void ComXf_DeInit(void)
{
    ComXf_Initialized = FALSE;
}

/**
 * @brief  分段 CRC 计算（不产生临时拷贝）。
 */
static uint16 ComXf_Crc16Update(uint16 crc, const uint8 *data, uint16 length)
{
    uint16 i;
    uint8 bit;

    for (i = 0U; i < length; ++i) {
        crc ^= (uint16)((uint16)data[i] << 8U);
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x8000U) != 0U) {
                crc = (uint16)((uint16)(crc << 1U) ^ COMXF_CRC_POLY);
            } else {
                crc = (uint16)(crc << 1U);
            }
        }
    }
    return crc;
}

uint16 ComXf_Crc16(const uint8 *data, uint16 length)
{
    if (data == NULL_PTR) {
        return COMXF_CRC_INIT;
    }
    return ComXf_Crc16Update(COMXF_CRC_INIT, data, length);
}

Std_ReturnType ComXf_Serialize(ComXf_TransformerIdType transformerId,
                               const void *appData, uint16 appLength,
                               uint8 *pduData, uint16 *pduLength)
{
    const uint8 *src = (const uint8 *)appData;
    uint16 total;
    uint16 crc;
    uint16 i;

    if ((appData == NULL_PTR) || (pduData == NULL_PTR) ||
        (pduLength == NULL_PTR) || (ComXf_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMXF, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (appLength > COMXF_MAX_PAYLOAD) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMXF, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    total = (uint16)(appLength + COMXF_HEADER_SIZE);
    pduData[0] = (uint8)(transformerId >> 8U);
    pduData[1] = (uint8)(transformerId & 0xFFU);
    pduData[2] = ComXf_Counter;
    for (i = 0U; i < appLength; ++i) {
        pduData[COMXF_HEADER_SIZE + i] = src[i];
    }

    crc = ComXf_Crc16Update(COMXF_CRC_INIT, &pduData[2], 1U);
    crc = ComXf_Crc16Update(crc, &pduData[COMXF_HEADER_SIZE], appLength);
    pduData[3] = (uint8)(crc >> 8U);
    pduData[4] = (uint8)(crc & 0xFFU);

    ++ComXf_Counter;
    *pduLength = total;
    return E_OK;
}

Std_ReturnType ComXf_Deserialize(const uint8 *pduData, uint16 pduLength,
                                 void *appData, uint16 appCapacity,
                                 uint16 *appLength)
{
    uint16 crc;
    uint16 expected;
    uint16 payloadLength;
    uint16 i;

    if ((pduData == NULL_PTR) || (appData == NULL_PTR) ||
        (appLength == NULL_PTR) || (ComXf_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMXF, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((pduLength < COMXF_HEADER_SIZE) ||
        (pduLength > (COMXF_MAX_PAYLOAD + COMXF_HEADER_SIZE))) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMXF, BSW_API_RECEIVE, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    payloadLength = (uint16)(pduLength - COMXF_HEADER_SIZE);
    if (payloadLength > appCapacity) {
        return E_NOT_OK;
    }

    expected = (uint16)(((uint16)pduData[3] << 8U) | (uint16)pduData[4]);
    crc = ComXf_Crc16Update(COMXF_CRC_INIT, &pduData[2], 1U);
    crc = ComXf_Crc16Update(crc, &pduData[COMXF_HEADER_SIZE], payloadLength);
    if (crc != expected) {
        return E_NOT_OK;
    }

    for (i = 0U; i < payloadLength; ++i) {
        ((uint8 *)appData)[i] = pduData[COMXF_HEADER_SIZE + i];
    }
    *appLength = payloadLength;
    return E_OK;
}

uint8 ComXf_GetCounter(void)
{
    return ComXf_Counter;
}

/**
 * @brief  线性换算并检查 sint32 范围。
 */
static boolean ComXf_CheckRange(long long value, sint32 *out)
{
    if ((value > COMXF_S32_MAX) || (value < COMXF_S32_MIN)) {
        return FALSE;
    }
    *out = (sint32)value;
    return TRUE;
}

Std_ReturnType ComXf_RawToPhysical(sint32 raw, const ComXf_LinearConfigType *config,
                                   sint32 *physical)
{
    long long scaled;
    long long divisor;

    if ((config == NULL_PTR) || (physical == NULL_PTR) ||
        (config->shift > 16U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMXF, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    divisor = 1LL << config->shift;
    scaled = ((long long)raw * (long long)config->scale) / divisor;
    scaled += (long long)config->offset;
    return (ComXf_CheckRange(scaled, physical) == TRUE) ? E_OK : E_NOT_OK;
}

Std_ReturnType ComXf_PhysicalToRaw(sint32 physical,
                                   const ComXf_LinearConfigType *config,
                                   sint32 *raw)
{
    long long divisor;
    long long value;

    if ((config == NULL_PTR) || (raw == NULL_PTR) ||
        (config->shift > 16U) || (config->scale == 0)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMXF, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    divisor = 1LL << config->shift;
    value = ((long long)physical - (long long)config->offset) * divisor;
    value /= (long long)config->scale;
    return (ComXf_CheckRange(value, raw) == TRUE) ? E_OK : E_NOT_OK;
}

Std_ReturnType ComXf_MapEnum(uint16 value, const ComXf_EnumMapEntryType *map,
                             uint8 count, uint16 *mapped)
{
    uint8 i;

    if ((map == NULL_PTR) || (mapped == NULL_PTR) || (count == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMXF, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < count; ++i) {
        if (map[i].from == value) {
            *mapped = map[i].to;
            return E_OK;
        }
    }
    return E_NOT_OK;
}

void ComXf_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMXF, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_COMXF;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
