/**
 * @file    ee_std_dfx.h
 * @brief   SmartCarOs DFX: register dump, stack trace, error snapshot and
 *          multi-channel diagnostic output.
 */

#ifndef OSEE_STD_DFX_H
#define OSEE_STD_DFX_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_DFX))

#define DFX_REG_GPR_NUM         32U
#define DFX_REG_SPECIAL_NUM     8U
#define DFX_SNAPSHOT_MAGIC      ((uint32_t)0x44465830UL) /* "DFX0" */
#define DFX_STACK_TRACE_DEPTH   8U

/** @brief Unified architecture register dump. */
typedef struct Dfx_RegDumpType_tag {
    uint32_t pc;
    uint32_t sp;
    uint32_t lr;
    uint32_t status;
    uint32_t cause;
    uint32_t trapval;
    uint32_t gpr[DFX_REG_GPR_NUM];
} Dfx_RegDumpType;

/** @brief Error snapshot retained in DFX-reserved memory. */
typedef struct Dfx_ErrorSnapshotType_tag {
    uint32_t        magic;
    uint32_t        errorCode;
    uint32_t        errorParam;
    Dfx_RegDumpType regs;
    uint32_t        stackTrace[DFX_STACK_TRACE_DEPTH];
    uint8_t         stackDepth;
    uint32_t        taskId;
    uint32_t        timestamp;
    uint32_t        checksum;
} Dfx_ErrorSnapshotType;

/** @brief Legacy register snapshot layout. */
typedef struct OsEE_DfxRegistersType_tag {
    uint32_t pc;
    uint32_t sp;
    uint32_t lr;
    uint32_t psr;
    uint32_t cause;
} OsEE_DfxRegistersType;

/** @brief Initialize DFX state and clear the error snapshot. */
void osEE_dfx_init(void);

/** @brief Legacy register dump. */
void osEE_dfx_dump_registers(OsEE_DfxRegistersType *regs);

/** @brief Capture stack contents to a caller-provided buffer. */
MemSize osEE_dfx_capture_stack(const OsEE_stack *sp, uint32_t words,
                               OsEE_stack *buffer);

/** @brief Trace the stack of a configured task. */
void osEE_dfx_task_trace_stack(TaskType task, uint32_t words);

/** @brief Legacy error report wrapper. */
void osEE_dfx_report(StatusType error);

/** @brief Specification register dump / stack trace / snapshot APIs. */
void osEE_hal_dump_registers(Dfx_RegDumpType *p_dump);
uint8_t Dfx_StackTrace(uint32_t *pOutAddrs, uint8_t maxDepth);
void Dfx_SaveErrorSnapshot(uint32_t errorCode, uint32_t errorParam);
boolean Dfx_GetErrorSnapshot(Dfx_ErrorSnapshotType *p_out);

/** @brief Hardware performance counters. */
uint32_t Dfx_GetCycleCount(void);
uint32_t Dfx_GetInstretCount(void);

/** @brief Weak hardware/output hooks. */
void osEE_dfx_hal_output(const char *tag, uint32_t value);
OsEE_bool osEE_dfx_hal_get_task_stack(TaskType task, OsEE_stack **p_tos,
                                      OsEE_stack **p_bos);
uint32_t osEE_dfx_hal_get_tick(void);
uint32_t osEE_dfx_hal_get_cycle_count(void);
uint32_t osEE_dfx_hal_get_instret_count(void);
uintptr_t *osEE_dfx_hal_get_frame_pointer(void);
OsEE_bool osEE_dfx_hal_address_valid(uintptr_t address);
void osEE_dfx_hal_dlt(uint16_t msgId, const char *tag, uint32_t value);
OsEE_bool osEE_dfx_hal_nvm_write(const Dfx_ErrorSnapshotType *p_snapshot);
OsEE_bool osEE_dfx_hal_nvm_read(Dfx_ErrorSnapshotType *p_snapshot);
void osEE_dfx_hal_xcp_sync(const Dfx_ErrorSnapshotType *p_snapshot);

#endif /* OSEE_HAS_DFX */

#endif /* OSEE_STD_DFX_H */
