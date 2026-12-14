/**
 * @file    ee_oo_trace.c
 * @brief   ARTI 事件环形缓冲实现。
 */

#include "ee_oo_trace.h"

#if (defined(OSEE_HAS_ARTI))

static OsEE_TraceEventRecordType osEE_trace_ring[OSEE_TRACE_RING_SIZE];
static uint16_t osEE_trace_head;
static uint16_t osEE_trace_total;

#if defined(__GNUC__)
#define OSEE_TRACE_WEAK     __attribute__((weak))
#else
#define OSEE_TRACE_WEAK
#endif

OSEE_TRACE_WEAK uint32_t osEE_trace_hal_get_tick(void)
{
    static uint32_t tick;
    ++tick;
    return tick;
}

void osEE_trace_init(void)
{
    osEE_trace_head = 0U;
    osEE_trace_total = 0U;
}

void osEE_trace_reset(void)
{
    osEE_trace_init();
}

void osEE_trace_record(OsEE_TraceEventType type, uint16_t id, uint32_t param)
{
    osEE_trace_ring[osEE_trace_head].timestamp = osEE_trace_hal_get_tick();
    osEE_trace_ring[osEE_trace_head].type = type;
    osEE_trace_ring[osEE_trace_head].id = id;
    osEE_trace_ring[osEE_trace_head].param = param;

    osEE_trace_head = (uint16_t)((osEE_trace_head + 1U) % OSEE_TRACE_RING_SIZE);
    if (osEE_trace_total < OSEE_TRACE_RING_SIZE) {
        ++osEE_trace_total;
    }
}

uint16_t osEE_trace_count(void)
{
    return osEE_trace_total;
}

OsEE_bool osEE_trace_read(uint16_t index, OsEE_TraceEventRecordType *event)
{
    uint16_t start;

    if ((event == NULL) || (index >= osEE_trace_total)) {
        return OSEE_FALSE;
    }

    start = (uint16_t)((osEE_trace_head + OSEE_TRACE_RING_SIZE -
                        osEE_trace_total) % OSEE_TRACE_RING_SIZE);
    *event = osEE_trace_ring[(uint16_t)((start + index) % OSEE_TRACE_RING_SIZE)];
    return OSEE_TRUE;
}

#endif /* OSEE_HAS_ARTI */
