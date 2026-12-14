/**
 * @file    Lin.c
 * @brief   Lin 实现：每通道 8 深度发送队列 + 弱 HAL。
 */

#include "Lin.h"
#include "LinIf.h"
#include "Det.h"

#define LIN_HAL_RETRY_LIMIT     ((uint8)3U)
#define LIN_PDU_COUNT           ((uint8)LIN_NUM_PDUS)

typedef struct Lin_TxEntryType_tag {
    uint8   id;
    uint8   length;
    uint8   data[LIN_MAX_DATA_LENGTH];
    uint8   retries;
} Lin_TxEntryType;

typedef struct Lin_ChannelType_tag {
    Lin_TxEntryType queue[LIN_TX_QUEUE_SIZE];
    uint8           head;
    uint8           tail;
    uint8           count;
} Lin_ChannelType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Lin_ChannelType Lin_Channels[LIN_NUM_CHANNELS];
static boolean Lin_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define LIN_WEAK    __attribute__((weak))
#else
#define LIN_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

LIN_WEAK Std_ReturnType Lin_Hal_Send(uint8 channel, uint8 id,
                                     const uint8 *data, uint8 length)
{
    (void)channel;
    (void)id;
    (void)data;
    (void)length;
    return E_OK;
}

/**
 * @brief  弹出发送队列头部元素并推进尾指针。
 */
static void Lin_DropHead(Lin_ChannelType *channel)
{
    channel->tail = (uint8)((channel->tail + 1U) % LIN_TX_QUEUE_SIZE);
    --channel->count;
}

void Lin_Init(void)
{
    uint8 ch;
    uint8 i;

    for (ch = 0U; ch < LIN_NUM_CHANNELS; ++ch) {
        Lin_Channels[ch].head = 0U;
        Lin_Channels[ch].tail = 0U;
        Lin_Channels[ch].count = 0U;
        for (i = 0U; i < LIN_TX_QUEUE_SIZE; ++i) {
            Lin_Channels[ch].queue[i].id = 0U;
            Lin_Channels[ch].queue[i].length = 0U;
            Lin_Channels[ch].queue[i].retries = 0U;
        }
    }
    Lin_Initialized = TRUE;
}

void Lin_DeInit(void)
{
    uint8 ch;

    for (ch = 0U; ch < LIN_NUM_CHANNELS; ++ch) {
        Lin_Channels[ch].head = 0U;
        Lin_Channels[ch].tail = 0U;
        Lin_Channels[ch].count = 0U;
    }
    Lin_Initialized = FALSE;
}

void Lin_MainFunction(void)
{
    uint8 ch;

    if (Lin_Initialized == FALSE) {
        return;
    }

    for (ch = 0U; ch < LIN_NUM_CHANNELS; ++ch) {
        Lin_ChannelType *channel = &Lin_Channels[ch];
        Lin_TxEntryType *entry;
        Std_ReturnType result;

        if (channel->count == 0U) {
            continue;
        }

        entry = &channel->queue[channel->tail];
        result = Lin_Hal_Send(ch, entry->id, entry->data, entry->length);
        if (result == E_OK) {
            uint8 id = entry->id;

            Lin_DropHead(channel);
            if ((id >= LIN_FRAME_ID_BASE) &&
                (id < (uint8)(LIN_FRAME_ID_BASE + LIN_PDU_COUNT))) {
                LinIf_TxConfirmation((PduIdType)(uint8)(id - LIN_FRAME_ID_BASE));
            }
        } else {
            ++entry->retries;
            if (entry->retries >= LIN_HAL_RETRY_LIMIT) {
                Lin_DropHead(channel);
                BSW_DET_REPORT(BSW_MODULE_ID_LIN, BSW_API_MAIN_FUNCTION,
                               BSW_E_INTERNAL);
            }
        }
    }
}

Std_ReturnType Lin_SendFrame(uint8 channel, uint8 id, const uint8 *data,
                             uint8 length)
{
    Lin_ChannelType *linChannel;
    Lin_TxEntryType *entry;
    uint8 i;

    if ((channel >= LIN_NUM_CHANNELS) || (Lin_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LIN, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((data == NULL_PTR) || (length == 0U) ||
        (length > LIN_MAX_DATA_LENGTH)) {
        BSW_DET_REPORT(BSW_MODULE_ID_LIN, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (id > LIN_MAX_FRAME_ID) {
        BSW_DET_REPORT(BSW_MODULE_ID_LIN, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    linChannel = &Lin_Channels[channel];
    if (linChannel->count >= LIN_TX_QUEUE_SIZE) {
        return E_NOT_OK;
    }

    entry = &linChannel->queue[linChannel->head];
    entry->id = id;
    entry->length = length;
    entry->retries = 0U;
    for (i = 0U; i < length; ++i) {
        entry->data[i] = data[i];
    }

    linChannel->head = (uint8)((linChannel->head + 1U) % LIN_TX_QUEUE_SIZE);
    ++linChannel->count;
    return E_OK;
}

void Lin_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_LIN, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_LIN;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
