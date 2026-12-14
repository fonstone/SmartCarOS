/**
 * @file    ee_oo_ioc.c
 * @brief   IOC 环形队列实现。
 */

#include "ee_oo_ioc.h"

#if (defined(OSEE_HAS_IOC))

#include "ee_hal_internal.h"

typedef struct OsEE_IocChannelType_tag {
    uint8_t  data[OSEE_IOC_RING_DEPTH][OSEE_IOC_MESSAGE_SIZE];
    uint16_t length[OSEE_IOC_RING_DEPTH];
    uint8_t  head;
    uint8_t  tail;
    uint32_t sent;
    uint32_t received;
    uint32_t dropped;
} OsEE_IocChannelType;

static OsEE_IocChannelType osEE_ioc_channels[OSEE_IOC_CHANNEL_NUMBER];

/**
 * @brief  拷贝字节（不依赖 libc）。
 */
static void osEE_ioc_copy(void *dst, const void *src, uint16_t length)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    uint16_t i;

    for (i = 0U; i < length; ++i) {
        d[i] = s[i];
    }
}

void osEE_ioc_init(void)
{
    IocChannelType ch;

    for (ch = 0U; ch < (IocChannelType)OSEE_IOC_CHANNEL_NUMBER; ++ch) {
        osEE_ioc_channels[ch].head = 0U;
        osEE_ioc_channels[ch].tail = 0U;
        osEE_ioc_channels[ch].sent = 0UL;
        osEE_ioc_channels[ch].received = 0UL;
        osEE_ioc_channels[ch].dropped = 0UL;
    }
}

StatusType osEE_ioc_send(IocChannelType channel, const void *data, uint16_t length)
{
    OsEE_IocChannelType *ioc;
    OsEE_reg flags;
    uint8_t next;

    if (channel >= (IocChannelType)OSEE_IOC_CHANNEL_NUMBER) {
        return E_OS_ID;
    }
    if ((data == NULL) || (length > (uint16_t)OSEE_IOC_MESSAGE_SIZE)) {
        return E_OS_VALUE;
    }

    ioc = &osEE_ioc_channels[channel];
    flags = osEE_hal_begin_nested_primitive();

    next = (uint8_t)((ioc->head + 1U) % OSEE_IOC_RING_DEPTH);
    if (next == ioc->tail) {
        ++ioc->dropped;
        osEE_hal_end_nested_primitive(flags);
        return E_OS_LIMIT;
    }

    osEE_ioc_copy(ioc->data[ioc->head], data, length);
    ioc->length[ioc->head] = length;
    ioc->head = next;
    ++ioc->sent;

    osEE_hal_end_nested_primitive(flags);
    return E_OK;
}

StatusType osEE_ioc_receive(IocChannelType channel, void *data, uint16_t capacity,
                            uint16_t *length)
{
    OsEE_IocChannelType *ioc;
    OsEE_reg flags;
    uint16_t copyLength;

    if ((channel >= (IocChannelType)OSEE_IOC_CHANNEL_NUMBER) ||
        (data == NULL) || (length == NULL)) {
        return E_OS_ID;
    }

    ioc = &osEE_ioc_channels[channel];
    flags = osEE_hal_begin_nested_primitive();

    if (ioc->head == ioc->tail) {
        osEE_hal_end_nested_primitive(flags);
        return E_OS_NOFUNC;
    }

    copyLength = ioc->length[ioc->tail];
    if (copyLength > capacity) {
        osEE_hal_end_nested_primitive(flags);
        return E_OS_VALUE;
    }

    osEE_ioc_copy(data, ioc->data[ioc->tail], copyLength);
    *length = copyLength;
    ioc->tail = (uint8_t)((ioc->tail + 1U) % OSEE_IOC_RING_DEPTH);
    ++ioc->received;

    osEE_hal_end_nested_primitive(flags);
    return E_OK;
}

StatusType osEE_ioc_get_status(IocChannelType channel, OsEE_IocStatusType *status)
{
    OsEE_IocChannelType *ioc;
    OsEE_reg flags;

    if ((channel >= (IocChannelType)OSEE_IOC_CHANNEL_NUMBER) ||
        (status == NULL)) {
        return E_OS_ID;
    }

    ioc = &osEE_ioc_channels[channel];
    flags = osEE_hal_begin_nested_primitive();

    status->sent = ioc->sent;
    status->received = ioc->received;
    status->dropped = ioc->dropped;
    status->pending = (uint16_t)((ioc->head + OSEE_IOC_RING_DEPTH - ioc->tail) %
                               OSEE_IOC_RING_DEPTH);

    osEE_hal_end_nested_primitive(flags);
    return E_OK;
}

StatusType osEE_ioc_flush(IocChannelType channel)
{
    OsEE_IocChannelType *ioc;
    OsEE_reg flags;

    if (channel >= (IocChannelType)OSEE_IOC_CHANNEL_NUMBER) {
        return E_OS_ID;
    }

    ioc = &osEE_ioc_channels[channel];
    flags = osEE_hal_begin_nested_primitive();
    ioc->head = 0U;
    ioc->tail = 0U;
    osEE_hal_end_nested_primitive(flags);
    return E_OK;
}

FUNC(StatusType, OS_CODE)
  IocSend
(
  VAR(IocChannelType, AUTOMATIC) channel,
  P2CONST(void, AUTOMATIC, OS_APPL_DATA) data,
  VAR(uint16_t, AUTOMATIC) length
)
{
    return osEE_ioc_send(channel, data, length);
}

FUNC(StatusType, OS_CODE)
  IocReceive
(
  VAR(IocChannelType, AUTOMATIC) channel,
  P2VAR(void, AUTOMATIC, OS_APPL_DATA) data,
  VAR(uint16_t, AUTOMATIC) capacity,
  P2VAR(uint16_t, AUTOMATIC, OS_APPL_DATA) length
)
{
    return osEE_ioc_receive(channel, data, capacity, length);
}

#endif /* OSEE_HAS_IOC */
