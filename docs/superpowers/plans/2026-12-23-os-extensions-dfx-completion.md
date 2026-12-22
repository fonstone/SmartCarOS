# OS Extensions and DFX Completion Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Complete SmartCarOs timing protection, ARTI/ORTI, DFX, stack monitoring, unified protection hooks and BSW integration against the AUTOSAR CP-aligned extension/DFX specification.

**Architecture:** Extend the existing OS extension modules (`ee_oo_tp`, `ee_oo_trace`, `ee_std_dfx`, `ee_std_stack_monitoring`, `ee_oo_protection`) with static tables and weak HAL hooks, wire them into scheduler/ISR/resource/error paths, expose BSW integration through `Scm`/`Dlt`/`Dem`/`Xcp`/`NvM`, and cover the work with host tests plus Cortex-M syntax checks.

**Tech Stack:** C99, host gcc tests, PowerShell check scripts, Cortex-M HAL.

**Spec:** `..\..\..\扩展与 DFX 完整实现规范（AUTOSAR CP 对齐）.md`

## Global Constraints

- C99, static allocation only, UTF-8 without BOM, LF, 4-space indentation, line width <= 120, final newline.
- Preserve existing APIs and the 90 existing host tests.
- Gate extension code with `OSEE_HAS_TIMING_PROTECTION`, `OSEE_HAS_ARTI`, `OSEE_HAS_DFX`, `OSEE_HAS_STACK_MONITORING`, `OSEE_HAS_PROTECTION_HOOK`.
- Monitoring module name remains `Scm` (not the historical name).
- BSW modules do not include OS headers; use `BSW_DET_REPORT`/`Std_ReturnType`.

## Review Focus

- Error path re-entry must force shutdown instead of recursively invoking ProtectionHook.
- Ring buffer full/overflow handling must preserve unread chronological order at 256 entries.
- DFX snapshot checksum must cover all bytes except the checksum field and survive copy/inspect round trips.
- Stack monitors must reject pointer bounds violations as well as sentinel corruption across task/ISR/system contexts.
- Protection errors must deduplicate periodic TP tick reports while still recording peak usage.

## Task 1: Feature gates and build wiring

**Files:**
- Modify: `tests/host/os_arch/ee_oscfg.h`
- Modify: `tools/build_host.ps1`, `tests/CMakeLists.txt`, `tools/check_syntax.ps1`, `tools/check_cortex_m_syntax.ps1`
- Test: `tests/host/test_os_extensions.c` (new)

- [ ] Enable all five extension gates in host config and Cortex-M check configs.
- [ ] Add `ee_oo_tp.c`, `ee_oo_trace.c`, `ee_std_dfx.c` to host/OS syntax source lists.
- [ ] Add host test registration in `tests/host/test_main.c`.

## Task 2: Timing protection completion

**Files:**
- Modify: `pkg/kernel/oo/ee_oo_tp.h`, `pkg/kernel/oo/ee_oo_tp.c`
- Modify: `pkg/kernel/oo/ee_oo_api_osek.c`, `pkg/kernel/oo/ee_oo_spinlock.c`
- Modify: `pkg/std/kernel/ee_std_activation_cb.c`

**Interfaces:**
- `OsEE_TpCtrlType`, `OsEE_TpIsrType`
- `osEE_tp_set_isr_config`, `osEE_tp_isr_enter`, `osEE_tp_isr_exit`
- `osEE_tp_lock_start`, `osEE_tp_lock_stop`
- `osEE_tp_get_task_max_exec`, `osEE_tp_get_task_max_lock`, `osEE_tp_get_task_min_arrival`, `osEE_tp_get_isr_max_exec`
- Aliases `E_OS_TP_EXECUTION`, `E_OS_TP_ARRIVAL`, `E_OS_TP_LOCK`, `E_OS_TP_ISR_EXEC`

- [ ] Write tests for execution budget, arrival interval, lock budget, ISR budget and peak/min statistics.
- [ ] Implement task state table, ISR table, peak tracking, report dedup and lock nesting.
- [ ] Wire IRQ disable/suspend, resources and spinlocks to lock start/stop.
- [ ] Run focused host tests and existing tests.

## Task 3: ARTI/ORTI completion

**Files:**
- Modify: `pkg/kernel/oo/ee_oo_trace.h`, `pkg/kernel/oo/ee_oo_trace.c`
- Modify: `pkg/kernel/oo/ee_oo_sched_partitioned.c`, `pkg/kernel/oo/ee_oo_sched_entry_points.c`, `pkg/kernel/oo/ee_oo_api_osek.c`
- Modify: `pkg/arch/cortex-m/ee_cortex_m_int.c`, `pkg/arch/cortex-m/ee_cortex_m_irqstub.c`

**Interfaces:**
- `Arti_EventEntryType`, `ARTI_MAX_EVENT_NUM = 256U`, event code macros.
- `osEE_arti_record_event`, `osEE_arti_read_event`, `osEE_arti_is_overflow`, `osEE_arti_get_event_count`.
- `ORTI_GetTaskStatus`, `ORTI_GetResourceStatus`, `ORTI_GetCurrentTask`.

- [ ] Write tests for event order, timestamp, overwrite overflow, and ORTI queries.
- [ ] Implement 256-entry ring with atomic recording and legacy `osEE_trace_*` compatibility wrappers.
- [ ] Instrument activation/ready/preempt/terminate/wait, ISR enter/exit, resource get/release and errors.

## Task 4: DFX completion

**Files:**
- Modify: `pkg/std/kernel/ee_std_dfx.h`, `pkg/std/kernel/ee_std_dfx.c`
- Create: `pkg/arch/cortex-m/ee_cortex_m_dfx.c`
- Modify: `pkg/arch/cortex-m/ee_cortex_m_swfrt.c`
- Modify: `pkg/arch/cortex-m/ee_cortex_m_irqstub.c`

**Interfaces:**
- `Dfx_RegDumpType`, `Dfx_ErrorSnapshotType`, `DFX_SNAPSHOT_MAGIC`.
- `osEE_hal_dump_registers`, `Dfx_StackTrace`, `Dfx_SaveErrorSnapshot`, `Dfx_GetErrorSnapshot`, `Dfx_GetCycleCount`, `Dfx_GetInstretCount`.
- Output hooks `osEE_dfx_hal_output`, DLT/NvM/XCP weak hooks.

- [ ] Write tests for register dump fields, bounded stack trace, snapshot magic/checksum/copy, and output hooks.
- [ ] Implement snapshot CRC32, persistence hook, DLT/XCP/NvM weak output channels and compatibility wrappers.
- [ ] Add Cortex-M register dump/cycle counter and wire hard-fault/exception path.

## Task 5: Stack monitoring completion

**Files:**
- Modify: `pkg/std/kernel/ee_std_stack_monitoring.h`, `pkg/std/kernel/ee_std_stack_monitoring.c`
- Modify: `pkg/arch/cortex-m/ee_cortex_m_cstart.c`, `pkg/arch/cortex-m/ee_cortex_m_irqstub.c`

**Interfaces:**
- `OSEE_STACK_FILL_PATTERN`, `OSEE_STACK_SENTINEL_NUM` aliases.
- `osEE_stack_calc_usage`, `osEE_stack_get_peak_percent`, `osEE_stack_init_context`, `osEE_stack_check_context`, `osEE_stack_get_context_peak_percent`.
- Context types: task, ISR, exception, system.

- [ ] Write tests for percent calculation, boundary/sentinel overflow, context peak tracking and task-ID queries.
- [ ] Implement all-scenario stack contexts and wire ISR/exception/system checks.

## Task 6: Unified hooks and protection policies

**Files:**
- Modify: `pkg/kernel/oo/ee_oo_protection.h`, `pkg/kernel/oo/ee_oo_protection.c`
- Modify: `pkg/kernel/oo/ee_kernel.h`, `pkg/kernel/oo/ee_os_start_and_down_kernel.c`

**Interfaces:**
- `ProtectionHookReturnType` and `PRO_*` aliases.
- 1/3-argument compatibility `osEE_ar_call_protection_error`.
- Runtime registration `osEE_register_protection_hook`, `osEE_register_application_hook`, `osEE_register_user_hook`.
- Force shutdown on reentrant protection error; policy execution for terminate task/app/restart/shutdown.

- [ ] Write tests for reentrant shutdown, policy dispatch, hook levels, ARTI/DFX/Dem/Dlt reporting.
- [ ] Implement multi-argument error entry, policy handling, hook registration and application/user hooks.

## Task 7: BSW integration and documentation

**Files:**
- Modify: `BSW/cal/Scm/api/Scm.h`, `BSW/cal/Scm/src/Scm.c`
- Possibly modify `BSW/cal/Xcp/src/Xcp.c`, `BSW/diag/Dlt/src/Dlt.c`, `BSW/diag/Dem/api/Dem.h` if needed.
- Modify docs: `doc/SmartCarOs-Architecture.md`, `doc/SmartCarOs-Module-Matrix.md`, `doc/SmartCarOs-Rebuild-Plan.md`, `doc/porting-cortex-m.md`, `README.md`.

- [ ] Add Scm DFX/TP/ARTI/stack observation APIs and DLT/Dem/XCP/NvM output path tests.
- [ ] Update docs with extension/DFX implementation and verification status.
- [ ] Run full host tests, ASan/UBSan build, syntax check, standard check, Cortex-M syntax, host build.
- [ ] Commit and push.
