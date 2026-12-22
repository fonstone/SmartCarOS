# BSW Service Layer Completion Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Complete SmartCarOs BSW service-layer modules (`EcuM`, `BswM`, `StbM`, `Tm`, `IoHwAb`, `WdgM`, `Common`, `Dfs`, `Det`) against the AUTOSAR CP-aligned BSW service-layer specification.

**Architecture:** Extend existing static BSW modules without changing their public section/MemMap conventions. Add the missing state stages, rule engine semantics, time-base states, timer expiry/callback API, IO inversion/direction/toggle, three WdgM supervisor types, common bit/CRC/math utilities, DFS file layer, and Det per-module counts/DFX hook; keep all existing APIs compatible.

**Tech Stack:** C99, static BSW modules, host gcc tests, PowerShell syntax/standard checks.

**Spec:** `..\..\BSW 服务层完整实现规范（AUTOSAR CP 对齐）.md`

## Global Constraints

- C99, static allocation only, UTF-8 without BOM, LF, 4-space indentation, line width <= 120, final newline.
- BSW modules do not include OS headers; use `BSW_DET_REPORT` / `Det_ReportError`, `Std_ReturnType`.
- Keep all existing APIs, existing 104 host tests and existing module behavior compatible.
- Preserve `LIB_START_SEC_*` / `LIB_STOP_SEC_*` + `Lib_MemMap.h` sections.
- Feature gates remain in `Bsw_Config.h`; no dynamic memory.

## Review Focus

- EcuM must reject or safely handle invalid state transitions and must persist before sleep.
- BswM high-priority satisfied rules must block lower-priority mode override; runOnce rules execute only on rising edge.
- StbM offset must not accumulate every MainFunction cycle; timeout must mark time base unsynchronized.
- Tm one-shot and periodic callbacks must fire once per expiry with wraparound-safe time deltas.
- IoHwAb inversion and direction checks must apply consistently to read/write/toggle.

## Task 1: Service tests and fixtures

**Files:**
- Create: `tests/host/test_bsw_services.c`
- Modify: `tests/host/test_main.c`

- [ ] Add K1-K4 tests covering EcuM state flow/wakeup/sleep, BswM rules/priority/edge/requests, StbM states/time, Tm expiry/callback, IoHwAb direction/invert/toggle, WdgM alive/deadline/logical, Det per-module counts/callback, Common bit/CRC/math, Dfs files/permissions.
- [ ] Run host build to observe expected RED (missing APIs).

## Task 2: EcuM and BswM

**Files:**
- Modify: `BSW/services/EcuM/api/EcuM.h`, `BSW/services/EcuM/src/EcuM.c`
- Modify: `BSW/services/BswM/api/BswM.h`, `BSW/services/BswM/src/BswM.c`

**Interfaces:**
- EcuM: 8 states, `EcuM_Init_PreOS`, `EcuM_StartOS`, `EcuM_Init_PostOS`, `EcuM_GoSleep`, `EcuM_Wakeup`, `EcuM_SetWakeupSource`, `EcuM_GetWakeupSource`, 0/1-arg RUN request compatibility.
- BswM: condition/action rule engine `BswM_RuleTable`, priority arbitration, edge `runOnce`, `BswM_RequestMode(uint16 ModeId, boolean Request)`, requester-mode compatibility helpers.

- [ ] Rewrite EcuM staged init/sleep/wakeup flow and weak HAL hooks.
- [ ] Rewrite BswM rule engine and default rules/actions.
- [ ] Run focused service tests and existing suite.

## Task 3: StbM, Tm, IoHwAb, WdgM

**Files:**
- Modify: `BSW/services/StbM/api/StbM.h`, `BSW/services/StbM/src/StbM.c`
- Modify: `BSW/services/Tm/api/Tm.h`, `BSW/services/Tm/src/Tm.c`
- Modify: `BSW/services/IoHwAb/api/IoHwAb.h`, `BSW/services/IoHwAb/src/IoHwAb.c`
- Modify: `BSW/services/WdgM/api/WdgM.h`, `BSW/services/WdgM/src/WdgM.c`

- [ ] Implement StbM `StbM_TimeType`/state enum/`GetTime`/`GetTimeBaseState` and fix offset accumulation/timeout.
- [ ] Implement Tm 4 predefined timers, config table, `Tm_Start/Stop/IsExpired/SetCallback` with Gpt hooks.
- [ ] Implement IoHwAb spec signal config/invert/direction/read/write/toggle aliases.
- [ ] Implement WdgM Alive/Deadline/Logical supervisor configs and APIs while keeping checkpoint API.

## Task 4: Common, Dfs, Det

**Files:**
- Modify: `BSW/Common/api/Std_Types.h`, `BSW/Common/api/Bsw.h`
- Create: `BSW/Common/api/Bsw_Common.h`, `BSW/Common/src/Bsw_Common.c`
- Modify: `BSW/services/Dfs/api/Dfs.h`, `BSW/services/Dfs/src/Dfs.c`
- Modify: `BSW/Common/api/Det.h`, `BSW/Common/src/Det.c`

- [ ] Add E_BUSY/E_TIMEOUT, bit macros, CRC/endian/alignment/math helpers.
- [ ] Add static DFS file layer with permissions/directory/read-write/seek/format.
- [ ] Add Det per-module counts, `Det_RegisterCallback`, 0/1-arg count compatibility, weak DFX hook.

## Task 5: Verification and documentation

- [ ] Run `tools/build_host.ps1`, WSL host tests (normal + ASan/UBSan), `tools/check_syntax.ps1`, `tools/check_standard.ps1`, `tools/check_cortex_m_syntax.ps1`.
- [ ] Update `README.md`, `doc/SmartCarOs-Architecture.md`, `doc/SmartCarOs-Module-Matrix.md`, `doc/SmartCarOs-Rebuild-Plan.md`, `tests/host/README.md` with service-layer completion and evidence.
- [ ] Commit and push.
