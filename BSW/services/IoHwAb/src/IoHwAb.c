/**
 * @file    IoHwAb.c
 * @brief   IoHwAb implementation: signal mapping, inversion, direction,
 *          digital toggle and analog/PWM passthrough.
 */

#include "IoHwAb.h"
#include "Dio.h"
#include "Adc.h"
#include "Det.h"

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

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

IOHWAB_WEAK const IoHwAb_SignalConfigType
    IoHwAb_SignalConfig[IOHWAB_MAX_SIGNAL_NUM] = {
    { 1U, 0x01U, FALSE, TRUE },   /* signal 0: digital input */
    { 1U, 0x02U, TRUE,  TRUE },   /* signal 1: inverted digital input */
    { 0U, 0x01U, FALSE, FALSE },  /* signal 2: digital output */
    { 0U, 0x02U, TRUE,  FALSE },  /* signal 3: inverted digital output */
    { 0U, 0x04U, FALSE, FALSE },  /* signal 4: analog input 0 */
    { 0U, 0x08U, FALSE, FALSE },  /* signal 5: analog input 1 */
    { 0U, 0x10U, FALSE, FALSE },  /* signal 6: PWM output 0 */
    { 0U, 0x20U, FALSE, FALSE }   /* signal 7: PWM output 1 */
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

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

static boolean IoHwAb_ResolveChannel(const IoHwAb_SignalConfigType *cfg,
                                     Dio_ChannelType *pChannel)
{
    uint8 pin = 0U;
    uint8 mask;

    if ((cfg == NULL_PTR) || (pChannel == NULL_PTR) || (cfg->portId >= 2U) ||
        (cfg->pinMask == 0U)) {
        return FALSE;
    }
    mask = cfg->pinMask;
    if ((mask & (uint8)(mask - 1U)) != 0U) {
        return FALSE;
    }
    while (((mask & 0x01U) == 0U) && (pin < 8U)) {
        mask = (uint8)(mask >> 1U);
        ++pin;
    }
    if (pin >= 8U) {
        return FALSE;
    }
    *pChannel = (Dio_ChannelType)((cfg->portId * 8U) + pin);
    return TRUE;
}

static const IoHwAb_SignalConfigType *IoHwAb_GetConfig(
    IoHwAb_SignalType signal)
{
    if ((IoHwAb_Initialized == FALSE) ||
        (signal >= (IoHwAb_SignalType)IOHWAB_MAX_SIGNAL_NUM)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_GET_MODE,
                       BSW_E_PARAM_ID);
        return NULL_PTR;
    }
    return &IoHwAb_SignalConfig[signal];
}

Std_ReturnType IoHwAb_ReadDigital(IoHwAb_SignalType signal, boolean *value)
{
    const IoHwAb_SignalConfigType *cfg;
    Dio_ChannelType channel;
    boolean hwValue;

    if (value == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    cfg = IoHwAb_GetConfig(signal);
    if (cfg == NULL_PTR) {
        return E_NOT_OK;
    }
    if ((cfg->isInput == FALSE) ||
        (IoHwAb_ResolveChannel(cfg, &channel) == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_RECEIVE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    hwValue = (Dio_ReadChannel(channel) == DIO_LEVEL_HIGH) ? TRUE : FALSE;
    *value = (hwValue != (cfg->invert != FALSE)) ? TRUE : FALSE;
    return E_OK;
}

Std_ReturnType IoHwAb_WriteDigital(IoHwAb_SignalType signal, boolean value)
{
    const IoHwAb_SignalConfigType *cfg;
    Dio_ChannelType channel;
    boolean hwValue;

    cfg = IoHwAb_GetConfig(signal);
    if (cfg == NULL_PTR) {
        return E_NOT_OK;
    }
    if ((cfg->isInput != FALSE) ||
        (IoHwAb_ResolveChannel(cfg, &channel) == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_TRANSMIT,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    hwValue = ((value != FALSE) != (cfg->invert != FALSE)) ? TRUE : FALSE;
    Dio_WriteChannel(channel, (hwValue == TRUE) ? DIO_LEVEL_HIGH
                                                : DIO_LEVEL_LOW);
    return E_OK;
}

Std_ReturnType IoHwAb_DigitalRead(uint16 SignalId, boolean *pValue)
{
    return IoHwAb_ReadDigital((IoHwAb_SignalType)SignalId, pValue);
}

Std_ReturnType IoHwAb_DigitalWrite(uint16 SignalId, boolean Value)
{
    return IoHwAb_WriteDigital((IoHwAb_SignalType)SignalId, Value);
}

Std_ReturnType IoHwAb_DigitalToggle(uint16 SignalId)
{
    const IoHwAb_SignalConfigType *cfg;
    Dio_ChannelType channel;
    boolean hwValue;
    boolean logicalValue;

    cfg = IoHwAb_GetConfig((IoHwAb_SignalType)SignalId);
    if (cfg == NULL_PTR) {
        return E_NOT_OK;
    }
    if ((cfg->isInput != FALSE) ||
        (IoHwAb_ResolveChannel(cfg, &channel) == FALSE)) {
        return E_NOT_OK;
    }
    hwValue = (Dio_ReadChannel(channel) == DIO_LEVEL_HIGH) ? TRUE : FALSE;
    logicalValue = (hwValue != (cfg->invert != FALSE)) ? TRUE : FALSE;
    return IoHwAb_WriteDigital((IoHwAb_SignalType)SignalId,
                               (logicalValue == TRUE) ? FALSE : TRUE);
}

Std_ReturnType IoHwAb_ReadAnalog(IoHwAb_SignalType signal, uint16 *value)
{
    uint8 channel;

    if (value == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((IoHwAb_Initialized == FALSE) || (signal < 4U) || (signal > 5U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_RECEIVE,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    channel = (uint8)(signal - 4U);
    (void)Adc_ReadGroup(0U, IoHwAb_AnalogBuffer);
    *value = IoHwAb_AnalogBuffer[channel];
    return E_OK;
}

Std_ReturnType IoHwAb_WritePwm(IoHwAb_SignalType signal, uint8 dutyPercent)
{
    uint8 channel;

    if (dutyPercent > 100U) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_TRANSMIT,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if ((IoHwAb_Initialized == FALSE) || (signal < 6U) || (signal > 7U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_TRANSMIT,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    channel = (uint8)(signal - 6U);
    IoHwAb_Hal_WritePwm(channel, dutyPercent);
    return E_OK;
}

void IoHwAb_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IOHWAB, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_IOHWAB;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
