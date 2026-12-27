# OS Memory Protection & Safety Completion Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Complete the SmartCarOs AUTOSAR OS memory-protection subsystem (OS-Applications, ACL, stack monitoring, protection hook, trusted functions, peripheral protection, MMU/SMMU/MPU/PMP) so it matches `AUTOSAR CP 内存保护与安全完整实现规范.md` and AUTOSAR CP semantics.

**Architecture:** Keep the ERIKA-derived kernel and the existing `osEE_*`/`OsEE_*`/`OSEE_*` naming. Extend `ee_oo_protection.*` into the complete OS-Application/ACL/trusted-function/peripheral/protection-hook layer, connect it to scheduler task switching and timer cleanup in `ee_std_mp.c`, harden the four memory drivers, and gate each capability behind the `OSEE_HAS_*` switches.

**Tech Stack:** C99, AUTOSAR compiler abstraction, ERIKA make (`mk/`), CMake host tests, gcc/WSL.

**Spec:** `D:\01 Learning\Erika3\AUTOSAR CP 内存保护与安全完整实现规范.md`

## Global Constraints

- Static allocation only: no `malloc`/dynamic memory for descriptors, page tables, ACL tables or trusted-function tables.
- Code/const/var sections use `OS_START_SEC_*` / `LIB_START_SEC_*` `MemMap` conventions where applicable.
- Feature gates: `OSEE_HAS_MEMORY_PROTECTION`, `OSEE_HAS_OS_APPLICATIONS`, `OSEE_HAS_TRUSTED_FUNCTION`, `OSEE_HAS_MMU`, `OSEE_HAS_SMMU`, `OSEE_HAS_MPU`, `OSEE_HAS_PERIPHERAL_PROTECTION`.
- Every protection error converges on `osEE_ar_call_protection_error`; `ProtectionHook` re-entry forces shutdown.
- Keep all existing host tests green (113 cases) and add dedicated H1–H5 tests.

## Tasks

### Task 1: Feature gates, status codes and types

**Files:** `pkg/common/cfg/ee_cfg.h`, `pkg/kernel/oo/ee_api_types.h`, `tests/host/os_arch/ee_oscfg.h`, `pkg/kernel/oo/ee_oo_protection.h`, `pkg/kernel/oo/ee_oo_tp.h`

- [x] Add derived `OSEE_HAS_OS_APPLICATIONS` for memory/service protection; add `OSEE_HAS_PROTECTION_API` header gate.
- [x] Append `E_OS_PROTECTION_PERIPHERAL`, `E_OS_PROTECTION_EXECUTE`, define `E_OS_TP_EXECUTION` alias and `E_NOT_OK`.
- [x] Extend `OsEE_AppDB`/`OsEE_AppCB` with spec fields and legacy aliases; add `OsEE_ObjectType`, ACL registration/lifecycle/current-app APIs.

### Task 2: Complete OS-Application model and ACL

**Files:** `pkg/kernel/oo/ee_oo_protection.c`, `pkg/kernel/oo/ee_kernel_types.h`

- [x] Implement default weak `osEE_app_db`, exported `osEE_app_cb`, runtime descriptor registration, state machine, startup/termination/restart cleanup (tasks, ISR2, alarms, schedule tables, counters, mutexes, hooks), restart task activation and `AllowAccess`.
- [x] Implement task-to-application resolution, ACL object registry, `CheckObjectAccess`, `CheckObjectOwnership`, `CheckTaskMemoryAccess`, `CheckISRMemoryAccess`, `GetApplicationID`, `GetCurrentApplicationID`, `TerminateApplication`, `AllowAccess`.
- [x] Integrate app context with task switch (`osEE_hal_mp_setup_ranges`), and call app startup hooks during `StartOS`.

### Task 3: Trusted Functions and priority cap

**Files:** `pkg/kernel/oo/ee_oo_protection.c`, `pkg/kernel/oo/ee_oo_protection.h`

- [x] Full `CallTrustedFunction`: validation, cross-core rejection, target app checks, context/range switch, priority cap, ISR2 disable/enable hooks, nested count, restoration with reentry/nesting limits.
- [x] Keep `osEE_call_trusted_function` and `osEE_trusted_function_register` compatible; add descriptor registration with target app/param check.

### Task 4: Peripheral protection

**Files:** `pkg/kernel/oo/ee_oo_protection.c`, `pkg/kernel/oo/ee_oo_protection.h`

- [x] Implement spec `ReadPeripheral/WritePeripheral/ModifyPeripheral` 8/16/32 with range check (`E_OS_PROTECTION_PERIPHERAL`), ACL check (`E_OS_ACCESS`) and kernel-context bypass; keep `osEE_*_peripheral*` wrappers.

### Task 5: Stack monitoring completion

**Files:** `pkg/std/kernel/ee_std_stack_monitoring.c`, `pkg/std/kernel/ee_std_stack_monitoring.h`

- [x] Add `osEE_stack_monitoring_light`, `osEE_stack_monitoring_all` full scan, per-task peak update dispatch, preserve all existing sentinel/context behavior.

### Task 6: Memory drivers and hardware abstraction

**Files:** `pkg/drivers/mmu/Mm_Mmu.*`, `pkg/drivers/smmu/Mm_Smmu.*`, `pkg/drivers/mpu/Mm_Mpu.*`, `pkg/drivers/pmp/Mm_Pmp.*`, `pkg/std/kernel/ee_std_mp.c`, `pkg/arch/cortex-m/ee_cortex_m_mp_internal.c`, ISA MPU files, `pkg/arch/cortex-m/ee_cortex_m_irqstub.c`, `ee_cortex_m_start.S`

- [x] MMU: auto 1GB/2MB/4KB granularity, block split, attr update/unmap for block/page, TLB maintenance, query API, spec `osEE_mmu_*` wrappers.
- [x] SMMU: atomic STE/CD setup, CFGI/config invalidation, attribute/unmap, query API, spec `osEE_smmu_*` wrappers.
- [x] MPU/PMP: fix attribute encodings/NAPOT/pmpcfg, region disable, app-range programming, wrappers.
- [x] Cortex-M MPU/RISC-V PMP app switching, fault handlers routing to protection error, runtime app context switch.

### Task 7: Build integration, tests and docs

**Files:** build scripts/CMake/check scripts, `tests/host/test_os_memory_protection.c`, `tests/host/test_main.c`, docs

- [x] Add driver/ee_std_mp sources to host test builds and feature gates to test config.
- [x] Add H1–H5 tests covering app isolation/lifecycle, ACL/service APIs, trusted function context/priority/cross-core/nesting, MMU/SMMU/MPU/PMP maps and faults, peripheral range/ACL, stack light/full/peak.
- [x] Run gcc host build + tests in WSL, syntax/standard checks; update README/architecture/matrix docs.
