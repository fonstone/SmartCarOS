/**
 * @file    IoHwAb.c
 * @brief   IoHwAb 实现：信号表映射到 Dio/Adc/Pwm。
 */

#include "IoHwAb.h"
#include "Dio.h"
#include "Adc.h"
#include "Det.h"

#define IOHWAB_NUM_SIGNALS  ((IoHwAb_SignalType)8U)

typedef struct IoHwAb_SignalConfigType_tag {
    IoHwAb_SignalKindType kind;
    uint8 channel;
    uint8 port;
} IoHwAb_SignalConfigType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const IoHwAb_SignalConfigType IoHwAb_SignalConfig[IOHWAB_NUM_SIGNALS] = {
    { IOHWAB_KIND_DIGITAL_IN,  0U, 1U },
    { IOHWAB_KIND_DIGITAL_IN,  1U, 1U },
    { IOHWAB_KIND_DIGITAL_OUT, 0U, 0U },
    { IOHWAB_KIND_DIGITAL_OUT, 1U, 0U },
    { IOHWAB_KIND_ANALOG_IN,   0U, 0U },
    { IOHWAB_KIND_ANALOG_IN,   1U, 0U },
    { IOHWAB_KIND_PWM_OUT,     0U, 0U },
    { IOHWAB_KIND_PWM_OUT,     1U, 0U }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Adc_ValueGroupType IoHwAb_AnalogBuffer[8];
static boolean IoHwAb_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define IOHWAB_WEAK     __attribute__((weak))
#else
#define IOHWAB_WEAK
#endif

IOHWAB_WEAK void IoHwAb_Hal_WritePwm(uint8 channel, uint8 dutyPercent)
{
    (void)channel;
    (void)dutyPercent;
}

void IoHwAb_Init(void)
{
    (void)Adc_SetupResultBuffer(0U, IoHwAb_AnalogBuffer);
    IoHwAb_Initialized = TRUE;
}

/**
 * @brief  校验信号并返回配置。
 */
static const IoHwAb_SignalConfigType *IoHwAb_GetConfig(IoHwAb_SignalType signal,
                                                       IoHwAb_SignalKindType kind)
{
    if ((signal >= IOHWAB_NUM_SIGNALS) || (IoHwAb_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return NULL_PTR;
    }
    if (IoHwAb_SignalConfig[signal].kind != kind) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_GET_MODE, BSW_E_PARAM_CONFIG);
        return NULL_PTR;
    }
    return &IoHwAb_SignalConfig[signal];
}

Std_ReturnType IoHwAb_ReadDigital(IoHwAb_SignalType signal, boolean *value)
{
    const IoHwAb_SignalConfigType *cfg;
    Dio_ChannelType channel;

    if (value == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    cfg = IoHwAb_GetConfig(signal, IOHWAB_KIND_DIGITAL_IN);
    if (cfg == NULL_PTR) {
        return E_NOT_OK;
    }

    channel = (Dio_ChannelType)(cfg->port * 8U + cfg->channel);
    *value = (Dio_ReadChannel(channel) == DIO_LEVEL_HIGH) ? TRUE : FALSE;
    return E_OK;
}

Std_ReturnType IoHwAb_WriteDigital(IoHwAb_SignalType signal, boolean value)
{
    const IoHwAb_SignalConfigType *cfg;
    Dio_ChannelType channel;

    cfg = IoHwAb_GetConfig(signal, IOHWAB_KIND_DIGITAL_OUT);
    if (cfg == NULL_PTR) {
        return E_NOT_OK;
    }

    channel = (Dio_ChannelType)(cfg->port * 8U + cfg->channel);
    Dio_WriteChannel(channel, (value == TRUE) ? DIO_LEVEL_HIGH : DIO_LEVEL_LOW);
    return E_OK;
}

Std_ReturnType IoHwAb_ReadAnalog(IoHwAb_SignalType signal, uint16 *value)
{
    const IoHwAb_SignalConfigType *cfg;

    if (value == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    cfg = IoHwAb_GetConfig(signal, IOHWAB_KIND_ANALOG_IN);
    if (cfg == NULL_PTR) {
        return E_NOT_OK;
    }

    (void)Adc_ReadGroup(0U, IoHwAb_AnalogBuffer);
    *value = IoHwAb_AnalogBuffer[cfg->channel];
    return E_OK;
}

Std_ReturnType IoHwAb_WritePwm(IoHwAb_SignalType signal, uint8 dutyPercent)
{
    const IoHwAb_SignalConfigType *cfg;

    if (dutyPercent > 100U) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_TRANSMIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    cfg = IoHwAb_GetConfig(signal, IOHWAB_KIND_PWM_OUT);
    if (cfg == NULL_PTR) {
        return E_NOT_OK;
    }

    IoHwAb_Hal_WritePwm(cfg->channel, dutyPercent);
    return E_OK;
}

void IoHwAb_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_IOHWAB;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
