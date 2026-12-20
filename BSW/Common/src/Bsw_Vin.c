/**
 * @file    Bsw_Vin.c
 * @brief   BSW 共享 VIN 数据源实现（静态存储，无动态内存）。
 */

#include "Bsw_Vin.h"
#include "Det.h"

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief 出厂默认 VIN。 */
static const uint8 BswVin_Default[BSW_VIN_LENGTH] = {
    (uint8)'S', (uint8)'M', (uint8)'A', (uint8)'R', (uint8)'T', (uint8)'C',
    (uint8)'A', (uint8)'R', (uint8)'O', (uint8)'S', (uint8)'V', (uint8)'I',
    (uint8)'N', (uint8)'0', (uint8)'0', (uint8)'0', (uint8)'1'
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 BswVin_Value[BSW_VIN_LENGTH];
static boolean BswVin_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static void BswVin_CopyDefault(void)
{
    uint8 i;

    for (i = 0U; i < BSW_VIN_LENGTH; ++i) {
        BswVin_Value[i] = BswVin_Default[i];
    }
    BswVin_Initialized = TRUE;
}

void BswVin_ResetDefault(void)
{
    BswVin_CopyDefault();
}

Std_ReturnType BswVin_Set(const uint8 *Vin)
{
    uint8 i;

    if (Vin == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWVIN, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (BswVin_Initialized == FALSE) {
        BswVin_CopyDefault();
    }
    for (i = 0U; i < BSW_VIN_LENGTH; ++i) {
        if ((Vin[i] < 0x20U) || (Vin[i] > 0x7EU)) {
            BSW_DET_REPORT(BSW_MODULE_ID_BSWVIN, BSW_API_SET_MODE,
                           BSW_E_PARAM_VALUE);
            return E_NOT_OK;
        }
    }
    for (i = 0U; i < BSW_VIN_LENGTH; ++i) {
        BswVin_Value[i] = Vin[i];
    }
    return E_OK;
}

Std_ReturnType BswVin_Get(uint8 *Vin)
{
    uint8 i;

    if (Vin == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_BSWVIN, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (BswVin_Initialized == FALSE) {
        BswVin_CopyDefault();
    }
    for (i = 0U; i < BSW_VIN_LENGTH; ++i) {
        Vin[i] = BswVin_Value[i];
    }
    return E_OK;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
