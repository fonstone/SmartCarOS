/**
 * @file    ee_std_dfx.c
 * @brief   SmartCarOs DFX implementation.
 */

#include "ee_std_dfx.h"

#if (defined(OSEE_HAS_DFX))

#include "ee_kernel.h"
#include <string.h>

#if (defined(OSEE_HAS_BSW_HOOKS))
extern uint8_t Scm_IsInitialized(void);
extern uint8_t Scm_ReportDfxEvent(uint16_t eventId, uint32_t value);
extern uint8_t Scm_StoreDfxSnapshot(const uint8_t *pData, uint16_t Length,
                                    uint32_t Checksum);
#endif /* OSEE_HAS_BSW_HOOKS */

#define OSEE_DFX_SNAPSHOT_SIZE  ((uint32_t)sizeof(Dfx_ErrorSnapshotType))
#define OSEE_DFX_CRC_SIZE       ((uint32_t)sizeof(uint32_t))

#if defined(__GNUC__)
#define OSEE_DFX_WEAK   __attribute__((weak))
#else
#define OSEE_DFX_WEAK
#endif

static Dfx_ErrorSnapshotType osEE_dfx_snapshot;
static Dfx_ErrorSnapshotType osEE_dfx_nvm_shadow;
static boolean osEE_dfx_snapshot_valid;
static uint32_t osEE_dfx_cycle_counter;
static uint32_t osEE_dfx_tick_counter;

static uint32_t osEE_dfx_crc32_update(uint32_t crc, uint8_t byte)
{
    uint8_t bit;

    crc ^= (uint32_t)byte;
    for (bit = 0U; bit < 8U; ++bit) {
        if ((crc & 0x01UL) != 0UL) {
            crc = (uint32_t)((crc >> 1U) ^ 0xEDB88320UL);
        } else {
            crc = (uint32_t)(crc >> 1U);
        }
    }
    return crc;
}

static uint32_t osEE_dfx_crc32(const void *data, uint32_t length)
{
    const uint8_t *bytes = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFUL;
    uint32_t i;

    for (i = 0U; i < length; ++i) {
        crc = osEE_dfx_crc32_update(crc, bytes[i]);
    }
    return (uint32_t)(crc ^ 0xFFFFFFFFUL);
}

static uint32_t osEE_dfx_current_tick(void)
{
    return osEE_dfx_hal_get_tick();
}

static uint32_t osEE_dfx_current_task_id(void)
{
    OsEE_CDB *p_cdb = osEE_get_curr_core();

    if ((p_cdb == NULL) || (p_cdb->p_ccb == NULL) ||
        (p_cdb->p_ccb->p_curr == NULL)) {
        return 0xFFFFFFFFUL;
    }
    return (uint32_t)p_cdb->p_ccb->p_curr->tid;
}

OSEE_DFX_WEAK void osEE_dfx_hal_output(const char *tag, uint32_t value)
{
    (void)tag;
    (void)value;
}

OSEE_DFX_WEAK OsEE_bool osEE_dfx_hal_get_task_stack(TaskType task,
                                                    OsEE_stack **p_tos,
                                                    OsEE_stack **p_bos)
{
    OsEE_KDB *p_kdb;
    OsEE_TDB *p_tdb;
    OsEE_SDB *p_sdb;

    if ((p_tos == NULL) || (p_bos == NULL)) {
        return OSEE_FALSE;
    }
    p_kdb = osEE_get_kernel();
    if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL) ||
        (task >= (TaskType)p_kdb->tdb_array_size)) {
        return OSEE_FALSE;
    }
    p_tdb = (*p_kdb->p_tdb_ptr_array)[task];
    if ((p_tdb == NULL) || (p_tdb->hdb.p_sdb == NULL) ||
        (p_tdb->hdb.p_sdb->p_bos == NULL) ||
        (p_tdb->hdb.p_sdb->stack_size == 0U) ||
        (p_tdb->hdb.p_sdb->stack_size == (MemSize)OSEE_SYSTEM_STACK)) {
        return OSEE_FALSE;
    }
    p_sdb = (OsEE_SDB *)p_tdb->hdb.p_sdb;
    *p_bos = (OsEE_stack *)p_sdb->p_bos;
    *p_tos = (OsEE_stack *)((uint8_t *)*p_bos - p_sdb->stack_size);
    return OSEE_TRUE;
}

OSEE_DFX_WEAK uint32_t osEE_dfx_hal_get_tick(void)
{
    ++osEE_dfx_tick_counter;
    return osEE_dfx_tick_counter;
}

OSEE_DFX_WEAK uint32_t osEE_dfx_hal_get_cycle_count(void)
{
    return ++osEE_dfx_cycle_counter;
}

OSEE_DFX_WEAK uint32_t osEE_dfx_hal_get_instret_count(void)
{
    return 0U;
}

OSEE_DFX_WEAK uintptr_t *osEE_dfx_hal_get_frame_pointer(void)
{
#if defined(__GNUC__)
    return (uintptr_t *)__builtin_frame_address(0);
#else
    return NULL;
#endif
}

OSEE_DFX_WEAK OsEE_bool osEE_dfx_hal_address_valid(uintptr_t address)
{
    if ((address == 0U) || ((address % sizeof(uintptr_t)) != 0U)) {
        return OSEE_FALSE;
    }
    return OSEE_TRUE;
}

OSEE_DFX_WEAK void osEE_dfx_hal_dlt(uint16_t msgId, const char *tag,
                                    uint32_t value)
{
    (void)tag;
#if (defined(OSEE_HAS_BSW_HOOKS))
    if (Scm_IsInitialized() != 0U) {
        (void)Scm_ReportDfxEvent(msgId, value);
    }
#else
    (void)msgId;
    (void)value;
#endif
}

OSEE_DFX_WEAK OsEE_bool osEE_dfx_hal_nvm_write(
    const Dfx_ErrorSnapshotType *p_snapshot)
{
    if (p_snapshot == NULL) {
        return OSEE_FALSE;
    }
    osEE_dfx_nvm_shadow = *p_snapshot;
#if (defined(OSEE_HAS_BSW_HOOKS))
    if (Scm_IsInitialized() != 0U) {
        (void)Scm_StoreDfxSnapshot((const uint8_t *)p_snapshot,
                                   (uint16_t)sizeof(*p_snapshot),
                                   p_snapshot->checksum);
    }
#endif
    return OSEE_TRUE;
}

OSEE_DFX_WEAK OsEE_bool osEE_dfx_hal_nvm_read(Dfx_ErrorSnapshotType *p_snapshot)
{
    uint32_t checksum;

    if ((p_snapshot == NULL) ||
        (osEE_dfx_nvm_shadow.magic != DFX_SNAPSHOT_MAGIC)) {
        return OSEE_FALSE;
    }
    checksum = osEE_dfx_crc32((const uint8_t *)&osEE_dfx_nvm_shadow,
                              OSEE_DFX_SNAPSHOT_SIZE - OSEE_DFX_CRC_SIZE);
    if (checksum != osEE_dfx_nvm_shadow.checksum) {
        return OSEE_FALSE;
    }
    *p_snapshot = osEE_dfx_nvm_shadow;
    return OSEE_TRUE;
}

OSEE_DFX_WEAK void osEE_dfx_hal_xcp_sync(
    const Dfx_ErrorSnapshotType *p_snapshot)
{
    (void)p_snapshot;
}

OSEE_DFX_WEAK void osEE_hal_dump_registers(Dfx_RegDumpType *p_dump)
{
    volatile uint32_t stack_marker = 0U;

    if (p_dump == NULL) {
        return;
    }
    (void)memset(p_dump, 0, sizeof(*p_dump));
    p_dump->sp = (uint32_t)(uintptr_t)&stack_marker;
#if defined(__GNUC__)
    p_dump->pc = (uint32_t)(uintptr_t)__builtin_return_address(0);
    p_dump->lr = p_dump->pc;
#endif
}

void osEE_dfx_init(void)
{
    (void)memset(&osEE_dfx_snapshot, 0, sizeof(osEE_dfx_snapshot));
    osEE_dfx_snapshot_valid = FALSE;
    if (osEE_dfx_hal_nvm_read(&osEE_dfx_snapshot) == OSEE_TRUE) {
        osEE_dfx_snapshot_valid = TRUE;
    }
    osEE_dfx_cycle_counter = 0U;
    osEE_dfx_tick_counter = 0U;
}

void osEE_dfx_dump_registers(OsEE_DfxRegistersType *regs)
{
    if (regs == NULL) {
        return;
    }
    osEE_dfx_hal_output("pc", regs->pc);
    osEE_dfx_hal_output("sp", regs->sp);
    osEE_dfx_hal_output("lr", regs->lr);
    osEE_dfx_hal_output("psr", regs->psr);
    osEE_dfx_hal_output("cause", regs->cause);
}

MemSize osEE_dfx_capture_stack(const OsEE_stack *sp, uint32_t words,
                               OsEE_stack *buffer)
{
    uint32_t i;

    if ((sp == NULL) || (buffer == NULL)) {
        return 0U;
    }

    for (i = 0U; i < words; ++i) {
        buffer[i] = sp[i];
    }
    return (MemSize)words;
}

void osEE_dfx_task_trace_stack(TaskType task, uint32_t words)
{
    OsEE_stack *p_tos = NULL;
    OsEE_stack *p_bos = NULL;

    if (osEE_dfx_hal_get_task_stack(task, &p_tos, &p_bos) == OSEE_FALSE) {
        osEE_dfx_hal_output("stack_task", (uint32_t)task);
        return;
    }

    if ((p_tos != NULL) && (p_bos != NULL) && (p_bos > p_tos)) {
        uint32_t available = (uint32_t)(p_bos - p_tos);
        if (words > available) {
            words = available;
        }
        osEE_dfx_hal_output("stack_words", words);
    }
}

uint8_t Dfx_StackTrace(uint32_t *pOutAddrs, uint8_t maxDepth)
{
    uintptr_t *p_fp;
    uint8_t depth = 0U;

    if ((pOutAddrs == NULL) || (maxDepth == 0U)) {
        return 0U;
    }
    p_fp = osEE_dfx_hal_get_frame_pointer();
    while ((p_fp != NULL) && (depth < maxDepth)) {
        uintptr_t next;
        uintptr_t lr;

        if (osEE_dfx_hal_address_valid((uintptr_t)p_fp) == OSEE_FALSE) {
            break;
        }
        next = p_fp[0];
        lr = p_fp[1];
        if (lr == 0U) {
            break;
        }
        pOutAddrs[depth] = (uint32_t)lr;
        ++depth;
        if ((next == 0U) || (next == (uintptr_t)p_fp)) {
            break;
        }
        p_fp = (uintptr_t *)next;
    }
    return depth;
}

void Dfx_SaveErrorSnapshot(uint32_t errorCode, uint32_t errorParam)
{
    Dfx_ErrorSnapshotType *p_snap = &osEE_dfx_snapshot;

    (void)memset(p_snap, 0, sizeof(*p_snap));
    p_snap->magic = DFX_SNAPSHOT_MAGIC;
    p_snap->errorCode = errorCode;
    p_snap->errorParam = errorParam;
    p_snap->taskId = osEE_dfx_current_task_id();
    p_snap->timestamp = osEE_dfx_current_tick();
    osEE_hal_dump_registers(&p_snap->regs);
    p_snap->stackDepth = Dfx_StackTrace(p_snap->stackTrace,
                                        (uint8_t)DFX_STACK_TRACE_DEPTH);
    p_snap->checksum = osEE_dfx_crc32((const uint8_t *)p_snap,
                                      OSEE_DFX_SNAPSHOT_SIZE -
                                      OSEE_DFX_CRC_SIZE);
    osEE_dfx_snapshot_valid = TRUE;

    osEE_dfx_hal_output("dfx_error", errorCode);
    osEE_dfx_hal_output("dfx_error_param", errorParam);
    osEE_dfx_hal_output("dfx_task", p_snap->taskId);
    osEE_dfx_hal_output("dfx_pc", p_snap->regs.pc);
    osEE_dfx_hal_output("dfx_sp", p_snap->regs.sp);
    osEE_dfx_hal_dlt((uint16_t)0x0520U, "dfx_error", errorCode);
    (void)osEE_dfx_hal_nvm_write(p_snap);
    osEE_dfx_hal_xcp_sync(p_snap);
}

boolean Dfx_GetErrorSnapshot(Dfx_ErrorSnapshotType *p_out)
{
    uint32_t checksum;

    if ((p_out == NULL) || (osEE_dfx_snapshot_valid == FALSE)) {
        return FALSE;
    }
    if (osEE_dfx_snapshot.magic != DFX_SNAPSHOT_MAGIC) {
        return FALSE;
    }
    checksum = osEE_dfx_crc32((const uint8_t *)&osEE_dfx_snapshot,
                              OSEE_DFX_SNAPSHOT_SIZE - OSEE_DFX_CRC_SIZE);
    if (checksum != osEE_dfx_snapshot.checksum) {
        return FALSE;
    }
    *p_out = osEE_dfx_snapshot;
    return TRUE;
}

uint32_t Dfx_GetCycleCount(void)
{
    return osEE_dfx_hal_get_cycle_count();
}

uint32_t Dfx_GetInstretCount(void)
{
    return osEE_dfx_hal_get_instret_count();
}

void osEE_dfx_report(StatusType error)
{
    Dfx_SaveErrorSnapshot((uint32_t)error, 0U);
}

#endif /* OSEE_HAS_DFX */
