/**
 * @file    Adc.c
 * @brief   Adc 实现：4 组，每组最多 8 通道。
 */

#include "Adc.h"

#define ADC_NUM_GROUPS      ((Adc_GroupType)4U)
#define ADC_CHANNELS_PER_GROUP  ((uint8)8U)

typedef struct Adc_GroupStateType_tag {
    Adc_ValueGroupType *buffer;
    Adc_ValueGroupType  last[ADC_CHANNELS_PER_GROUP];
    Adc_StatusType      status;
    uint8               channels;
} Adc_GroupStateType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Adc_GroupStateType Adc_Groups[ADC_NUM_GROUPS];
static boolean Adc_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define ADC_WEAK    __attribute__((weak))
#else
#define ADC_WEAK
#endif

ADC_WEAK Adc_ValueGroupType Adc_Hal_ReadChannel(uint8 channel)
{
    return (Adc_ValueGroupType)(channel * 64U);
}

void Adc_Init(void)
{
    Adc_GroupType g;
    uint8 c;

    for (g = 0U; g < ADC_NUM_GROUPS; ++g) {
        Adc_Groups[g].buffer = NULL_PTR;
        Adc_Groups[g].status = ADC_IDLE;
        Adc_Groups[g].channels = ADC_CHANNELS_PER_GROUP;
        for (c = 0U; c < ADC_CHANNELS_PER_GROUP; ++c) {
            Adc_Groups[g].last[c] = 0U;
        }
    }
    Adc_Initialized = TRUE;
}

void Adc_DeInit(void)
{
    Adc_Initialized = FALSE;
}

Std_ReturnType Adc_SetupResultBuffer(Adc_GroupType Group,
                                     Adc_ValueGroupType *DataBufferPtr)
{
    if ((Group >= ADC_NUM_GROUPS) || (Adc_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ADC, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (DataBufferPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ADC, BSW_API_SET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    Adc_Groups[Group].buffer = DataBufferPtr;
    return E_OK;
}

void Adc_StartGroupConversion(Adc_GroupType Group)
{
    uint8 c;

    if ((Group >= ADC_NUM_GROUPS) || (Adc_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ADC, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return;
    }
    if (Adc_Groups[Group].status == ADC_BUSY) {
        return;
    }

    Adc_Groups[Group].status = ADC_BUSY;
    for (c = 0U; c < Adc_Groups[Group].channels; ++c) {
        Adc_Groups[Group].last[c] = Adc_Hal_ReadChannel(c);
    }
    Adc_Groups[Group].status = ADC_COMPLETED;

    if (Adc_Groups[Group].buffer != NULL_PTR) {
        for (c = 0U; c < Adc_Groups[Group].channels; ++c) {
            Adc_Groups[Group].buffer[c] = Adc_Groups[Group].last[c];
        }
    }
}

void Adc_StopGroupConversion(Adc_GroupType Group)
{
    if (Group < ADC_NUM_GROUPS) {
        Adc_Groups[Group].status = ADC_IDLE;
    }
}

Std_ReturnType Adc_ReadGroup(Adc_GroupType Group,
                             Adc_ValueGroupType *DataBufferPtr)
{
    uint8 c;

    if ((Group >= ADC_NUM_GROUPS) || (Adc_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ADC, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (DataBufferPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ADC, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    if (Adc_Groups[Group].status == ADC_IDLE) {
        Adc_StartGroupConversion(Group);
    }

    for (c = 0U; c < Adc_Groups[Group].channels; ++c) {
        DataBufferPtr[c] = Adc_Groups[Group].last[c];
    }
    return E_OK;
}

Adc_StatusType Adc_GetGroupStatus(Adc_GroupType Group)
{
    if (Group >= ADC_NUM_GROUPS) {
        return ADC_IDLE;
    }
    return Adc_Groups[Group].status;
}

void Adc_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ADC, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_ADC;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
