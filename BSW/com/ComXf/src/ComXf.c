/**
 * @file    ComXf.c
 * @brief   ComXf 实现：头 + 载荷 + CRC16-CCITT。
 */

#include "ComXf.h"
#include "Det.h"

#define COMXF_CRC_INIT  ((uint16)0xFFFFU)
#define COMXF_CRC_POLY  ((uint16)0x1021U)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 ComXf_Counter;
static boolean ComXf_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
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

uint16 ComXf_Crc16(const uint8 *data, uint16 length)
{
    uint16 crc = COMXF_CRC_INIT;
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

Std_ReturnType ComXf_Serialize(ComXf_TransformerIdType transformerId,
                               const void *appData, uint16 appLength,
                               uint8 *pduData, uint16 *pduLength)
{
    const uint8 *src = (const uint8 *)appData;
    uint16 total;
    uint16 crc;
    uint16 i;

    if ((appData == NULL_PTR) || (pduData == NULL_PTR) || (pduLength == NULL_PTR) ||
        (ComXf_Initialized == FALSE)) {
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

    crc = ComXf_Crc16(&pduData[2], (uint16)(total - 4U));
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

    if ((pduData == NULL_PTR) || (appData == NULL_PTR) || (appLength == NULL_PTR) ||
        (ComXf_Initialized == FALSE)) {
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
    crc = ComXf_Crc16(&pduData[2], (uint16)(pduLength - 2U));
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

void ComXf_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_COMXF, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_COMXF;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
