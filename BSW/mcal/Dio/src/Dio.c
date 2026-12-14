/**
 * @file    Dio.c
 * @brief   Dio 实现：通道表 + 弱 HAL 钩子。
 */

#include "Dio.h"

#define DIO_NUM_CHANNELS    ((Dio_ChannelType)16U)
#define DIO_NUM_PORTS       ((Dio_PortType)2U)

typedef struct Dio_ChannelConfigType_tag {
    uint8 port;
    uint8 pin;
    uint8 direction;    /* 0=输入 1=输出 */
} Dio_ChannelConfigType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const Dio_ChannelConfigType Dio_ChannelConfig[DIO_NUM_CHANNELS] = {
    { 0U, 0U, 1U }, { 0U, 1U, 1U }, { 0U, 2U, 1U }, { 0U, 3U, 1U },
    { 0U, 4U, 1U }, { 0U, 5U, 1U }, { 0U, 6U, 1U }, { 0U, 7U, 1U },
    { 1U, 0U, 0U }, { 1U, 1U, 0U }, { 1U, 2U, 0U }, { 1U, 3U, 0U },
    { 1U, 4U, 0U }, { 1U, 5U, 0U }, { 1U, 6U, 0U }, { 1U, 7U, 0U }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Dio_PortLevelType Dio_OutputShadow[DIO_NUM_PORTS];
static Dio_PortLevelType Dio_InputShadow[DIO_NUM_PORTS];
static boolean Dio_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define DIO_WEAK    __attribute__((weak))
#else
#define DIO_WEAK
#endif

DIO_WEAK Dio_LevelType Dio_Hal_ReadPin(uint8 port, uint8 pin)
{
    (void)port;
    (void)pin;
    return DIO_LEVEL_LOW;
}

DIO_WEAK void Dio_Hal_WritePin(uint8 port, uint8 pin, Dio_LevelType level)
{
    (void)port;
    (void)pin;
    (void)level;
}

void Dio_Init(void)
{
    uint8 i;

    for (i = 0U; i < DIO_NUM_PORTS; ++i) {
        Dio_OutputShadow[i] = (Dio_PortLevelType)0U;
        Dio_InputShadow[i] = (Dio_PortLevelType)0U;
    }
    Dio_Initialized = TRUE;
}

Dio_LevelType Dio_ReadChannel(Dio_ChannelType ChannelId)
{
    const Dio_ChannelConfigType *cfg;

    if (ChannelId >= DIO_NUM_CHANNELS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DIO, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return DIO_LEVEL_LOW;
    }

    cfg = &Dio_ChannelConfig[ChannelId];
    if (cfg->direction == (uint8)0U) {
        Dio_InputShadow[cfg->port] = (Dio_PortLevelType)(
            (Dio_InputShadow[cfg->port] & (Dio_PortLevelType)~(1U << cfg->pin)) |
            ((Dio_Hal_ReadPin(cfg->port, cfg->pin) != DIO_LEVEL_LOW)
                 ? (Dio_PortLevelType)(1U << cfg->pin)
                 : (Dio_PortLevelType)0U));
    }

    if (cfg->direction == (uint8)0U) {
        return ((Dio_InputShadow[cfg->port] &
                 (Dio_PortLevelType)(1U << cfg->pin)) != 0U)
                   ? DIO_LEVEL_HIGH
                   : DIO_LEVEL_LOW;
    }

    return ((Dio_OutputShadow[cfg->port] &
             (Dio_PortLevelType)(1U << cfg->pin)) != 0U)
               ? DIO_LEVEL_HIGH
               : DIO_LEVEL_LOW;
}

void Dio_WriteChannel(Dio_ChannelType ChannelId, Dio_LevelType Level)
{
    const Dio_ChannelConfigType *cfg;

    if (ChannelId >= DIO_NUM_CHANNELS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DIO, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return;
    }

    cfg = &Dio_ChannelConfig[ChannelId];
    if (cfg->direction == (uint8)0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_DIO, BSW_API_TRANSMIT, BSW_E_PARAM_CONFIG);
        return;
    }

    if (Level != DIO_LEVEL_LOW) {
        Dio_OutputShadow[cfg->port] |= (Dio_PortLevelType)(1U << cfg->pin);
    } else {
        Dio_OutputShadow[cfg->port] &= (Dio_PortLevelType)~(1U << cfg->pin);
    }

    Dio_Hal_WritePin(cfg->port, cfg->pin, Level);
}

Dio_LevelType Dio_FlipChannel(Dio_ChannelType ChannelId)
{
    Dio_LevelType level = Dio_ReadChannel(ChannelId);
    Dio_LevelType next = (level == DIO_LEVEL_LOW) ? DIO_LEVEL_HIGH : DIO_LEVEL_LOW;

    Dio_WriteChannel(ChannelId, next);
    return next;
}

Dio_PortLevelType Dio_ReadPort(Dio_PortType PortId)
{
    if (PortId >= DIO_NUM_PORTS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DIO, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return (Dio_PortLevelType)0U;
    }
    return Dio_InputShadow[PortId];
}

void Dio_WritePort(Dio_PortType PortId, Dio_PortLevelType Level)
{
    uint8 pin;

    if (PortId >= DIO_NUM_PORTS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DIO, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return;
    }

    Dio_OutputShadow[PortId] = Level;
    for (pin = 0U; pin < 8U; ++pin) {
        Dio_Hal_WritePin(PortId, pin,
                         ((Level & (Dio_PortLevelType)(1U << pin)) != 0U)
                             ? DIO_LEVEL_HIGH
                             : DIO_LEVEL_LOW);
    }
}

void Dio_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DIO, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_DIO;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
