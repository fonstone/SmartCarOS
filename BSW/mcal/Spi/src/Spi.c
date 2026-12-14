/**
 * @file    Spi.c
 * @brief   Spi 实现：8 通道 × 32 字节 IB + 序列映射。
 */

#include "Spi.h"

#define SPI_NUM_CHANNELS    ((Spi_ChannelType)8U)
#define SPI_NUM_SEQUENCES   ((Spi_SequenceType)4U)
#define SPI_IB_SIZE         ((uint16)32U)

typedef struct Spi_ChannelStateType_tag {
    Spi_DataBufferType tx[SPI_IB_SIZE];
    Spi_DataBufferType rx[SPI_IB_SIZE];
    uint16 length;
} Spi_ChannelStateType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Spi_ChannelStateType Spi_Channels[SPI_NUM_CHANNELS];
static Spi_StatusType Spi_Status;
static boolean Spi_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/* 序列→通道映射：每个序列固定 2 个通道，便于演示与裁剪。 */
#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const Spi_ChannelType Spi_SequenceMap[SPI_NUM_SEQUENCES][2] = {
    { 0U, 1U }, { 2U, 3U }, { 4U, 5U }, { 6U, 7U }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define SPI_WEAK    __attribute__((weak))
#else
#define SPI_WEAK
#endif

SPI_WEAK Std_ReturnType Spi_Hal_Transfer(uint8 channel, const uint8 *tx,
                                         uint8 *rx, uint16 length)
{
    uint16 i;
    for (i = 0U; i < length; ++i) {
        rx[i] = tx[i];
    }
    (void)channel;
    return E_OK;
}

void Spi_Init(void)
{
    Spi_ChannelType ch;
    uint16 i;

    for (ch = 0U; ch < SPI_NUM_CHANNELS; ++ch) {
        for (i = 0U; i < SPI_IB_SIZE; ++i) {
            Spi_Channels[ch].tx[i] = 0U;
            Spi_Channels[ch].rx[i] = 0U;
        }
        Spi_Channels[ch].length = SPI_IB_SIZE;
    }
    Spi_Initialized = TRUE;
    Spi_Status = SPI_IDLE;
}

void Spi_DeInit(void)
{
    Spi_Initialized = FALSE;
    Spi_Status = SPI_UNINIT;
}

Std_ReturnType Spi_WriteIB(Spi_ChannelType Channel,
                           const Spi_DataBufferType *DataBufferPtr)
{
    uint16 i;

    if ((Channel >= SPI_NUM_CHANNELS) || (Spi_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SPI, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (DataBufferPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SPI, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    for (i = 0U; i < Spi_Channels[Channel].length; ++i) {
        Spi_Channels[Channel].tx[i] = DataBufferPtr[i];
    }
    return E_OK;
}

Std_ReturnType Spi_ReadIB(Spi_ChannelType Channel,
                          Spi_DataBufferType *DataBufferPointer)
{
    uint16 i;

    if ((Channel >= SPI_NUM_CHANNELS) || (Spi_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SPI, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (DataBufferPointer == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SPI, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    for (i = 0U; i < Spi_Channels[Channel].length; ++i) {
        DataBufferPointer[i] = Spi_Channels[Channel].rx[i];
    }
    return E_OK;
}

Std_ReturnType Spi_SyncTransmit(Spi_SequenceType Sequence)
{
    uint8 idx;
    Std_ReturnType ret = E_OK;

    if ((Sequence >= SPI_NUM_SEQUENCES) || (Spi_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SPI, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    Spi_Status = SPI_BUSY;
    for (idx = 0U; idx < 2U; ++idx) {
        Spi_ChannelType ch = Spi_SequenceMap[Sequence][idx];
        ret = Spi_Hal_Transfer(ch, Spi_Channels[ch].tx, Spi_Channels[ch].rx,
                               Spi_Channels[ch].length);
        if (ret != E_OK) {
            break;
        }
    }
    Spi_Status = SPI_IDLE;

    return ret;
}

Std_ReturnType Spi_AsyncTransmit(Spi_SequenceType Sequence)
{
    return Spi_SyncTransmit(Sequence);
}

Spi_StatusType Spi_GetStatus(void)
{
    return Spi_Initialized ? Spi_Status : SPI_UNINIT;
}

void Spi_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SPI, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_SPI;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
