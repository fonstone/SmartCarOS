# OS 启动与关机完整实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this
> plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 按《AUTOSAR CP 启动与关机完整实现规范》补全 SmartCarOs OS 内核的五态状态机、
多核三次启动屏障与关机屏障、应用模式解析、分级关机清理、ControlIdle/Idle 低功耗、
钩子调用与 BSW 启动时序对接，保持既有 OS 公开 API 与测试兼容。

**Architecture:** 在既有 `pkg/kernel/oo` 对象层上扩展 `OsEE_KDB`/`OsEE_CCB` 运行期字段与
`OsEE_barrier_t`，以 KDB 五态为主状态并与既有 `os_status` 同步；`StartOS`/`ShutdownOS`
保留原有 API 签名，核心流程由 `osEE_StartOS`/`osEE_ShutdownOS` 实现；关机按硬件计数器、
Alarm/Schedule Table、任务、Resource/Spinlock、OS-Application、全局钩子、多核屏障顺序执行；
Idle 任务统一经 `osEE_idle_task_func` 管理空闲低功耗与抢占点；Cortex-M 提供 NOP/WFI/停机
与 HAL 弱默认覆盖。

**Tech Stack:** C99、AUTOSAR OS 类型/状态、`OS_START_SEC_CODE`/`Lib_MemMap` 兼容分节、静态分配、主机 gcc/WSL 测试与 ASan/UBSan、Cortex-M 语法检查。

**Spec:** `D:\01 Learning\Erika3\AUTOSAR CP 启动与关机完整实现规范.md`

## Global Constraints

- UTF-8 无 BOM、LF、4 空格、行宽 <= 120、文件末尾单换行。
- 所有 KDB/CCB 字段、屏障、节点池、钩子状态静态分配，禁止动态内存。
- 启动状态流转只允许 UNINITIALIZED → INITIALIZED → STARTING → STARTED → SHUTDOWN；启动阶段任意错误进入 SHUTDOWN。
- 参数/状态错误经 ErrorHook 上报并设置 OS 服务 ID；关机错误传播给 ShutdownHook。
- 多核启动三次屏障与关机屏障使用双位图自旋屏障，单核编译期裁剪为无锁路径。
- 不引入历史监控命名；监控模块保持 `Scm`。
- 保持既有 `StartOS/ShutdownOS/GetActiveApplicationMode/ShutdownAllCores` 及现有测试/构建兼容。

## Review Focus

- KDB/CCB 数据初始化字段完整性、SN 空闲链表、Idle 初始运行态与最低优先级。
- StartOS 状态校验、前置配置检查、应用模式 DONOTCARE/默认/冲突规则、StartupHook 调用上下文。
- 三屏障参与掩码/退出位清位/复用与回调，单核编译不引用多核 HAL。
- ShutdownOS 清理顺序、资源/自旋锁释放、多核 shutdown barrier、ShutdownAllCores 跨核信号。
- ControlIdle 上下文/取值校验、Idle 循环 HALT/NO_HALT 与抢占点，GetActiveApplicationMode 与状态一致。

---

### Task 1: 类型与内核控制块扩展

**Files:**
- Modify: `pkg/kernel/oo/ee_api_types.h`、`pkg/kernel/oo/ee_kernel_types.h`
- Modify: `pkg/kernel/oo/ee_os_start_and_down_kernel.h`

- [x] 增加五态 `OsEE_StateType`、`IdleModeType`、`DONOTCARE`、`APP_MODE_NUM`、`CORE/OS_CORE` 默认值。
- [x] KDB 增加状态、核心掩码、关机掩码、启动核心数、活动模式、三次启动屏障、关机屏障与初始化错误字段；CCB 增加 `coreState` 与 `idle_halt_enable`。
- [x] 增加 `OsEE_barrier_t` 双位图结构、屏障初始化/同步及启动关机内核原型。

### Task 2: 数据初始化与五态启动流程

**Files:**
- Modify: `pkg/kernel/oo/ee_os_start_and_down_kernel.c`
- Modify: `pkg/kernel/oo/ee_oo_api_osek.c`
- Modify: `pkg/arch/cortex-m/ee_cortex_m_cstart.c`
- Modify: `pkg/kernel/oo/ee_oo_schedule_table.[ch]`、`pkg/kernel/oo/ee_oo_protection.[ch]`

- [x] 实现 `osEE_kernel_data_init`、`osEE_kcb_data_init`、`osEE_ccb_data_init`、
  `osEE_idle_task_init`，初始化 KDB/CCB/TCB/SN 与 Idle。
- [x] 实现 `osEE_StartOS`：状态校验、前置检查、多核屏障 1/2/3、主核 CPU 启动、
  模式解析、StartupHook、autostart Alarm/Schedule Table/Task、IOC 初始化、
  硬件计数器启动与 Idle 启动。
- [x] 应用模式解析实现 DONOTCARE 继承/默认回退、非法模式与多核冲突 ErrorHook+强制关机。

### Task 3: 关机清理、多核关机与 ControlIdle

**Files:**
- Modify: `pkg/kernel/oo/ee_os_start_and_down_kernel.c`
- Modify: `pkg/kernel/oo/ee_oo_multicore.c`
- Modify: `pkg/kernel/oo/ee_oo_api_osek.h`、`pkg/kernel/oo/ee_oo_protection.c`
- Modify: `pkg/std/kernel/ee_std_activation_cb.c`

- [x] 实现 `osEE_ShutdownOS`：关中断、状态置 SHUTDOWN、停止计数器/Alarm/Schedule Table、
  终止任务、释放 Resource/Spinlock、OS-Application 关机、ShutdownHook、多核屏障与最终停机。
- [x] `ShutdownAllCores` 广播跨核关机信号并汇入关机流程；非主核直接 ShutdownOS。
- [x] 实现 `ControlIdle` 上下文/模式校验、Idle 任务低功耗循环与抢占点。
- [x] 增加弱 HAL 默认（NOP/WFI/停机/计数器/喂狗）与 Cortex-M 强实现。

### Task 4: 主机测试与验收

**Files:**
- Create: `tests/host/test_os_startup.c`
- Create: `tests/host/os_arch/*`（主机 OS 配置/HAL 桩头）
- Modify: `tests/host/test_main.c`、`tools/build_host.ps1`、`tests/CMakeLists.txt`

- [x] 增加 I1–I4 主机测试：数据初始化/状态机、StartOS 屏障/autostart/钩子、Shutdown 清理与错误路径、ControlIdle/应用模式解析。
- [x] 运行 Windows 主机构建、WSL 全量测试、ASan/UBSan、`check_syntax.ps1`、`check_standard.ps1`、`check_cortex_m_syntax.ps1`。
- [x] 更新 `doc/SmartCarOs-Architecture.md`、`doc/SmartCarOs-Appendix-A.md`、
  `doc/SmartCarOs-Module-Matrix.md`、`doc/SmartCarOs-Rebuild-Plan.md`、`tests/host/README.md`。

## Completion Record

- 新增 `tests/host/test_os_startup.c` 8 项用例（I1–I4）并注册到 `test_main.c`；
  主机配置 `tests/host/os_arch/` 提供 OS 启动/关机测试用单核配置与 HAL 桩头。
- WSL gcc 全量主机测试：90 tests, 0 failure（含 `-fsanitize=address,undefined`）。
- 三核临时专项测试通过：屏障位图/退出清位/复用、主从模式冲突、关机屏障、
  `ShutdownAllCores` 主/从核路径与跨核关机信号。
- `tools/build_host.ps1`：103 个源文件链接成功（`build/smartcaros_tests.exe`）。
- `tools/check_syntax.ps1`：83 个 LIB/BSW/drivers 文件 0 失败；14 个 OS 内核文件 0 失败。
- `tools/check_standard.ps1`：438 文件 0 违规（BOM/Tab/行宽/末尾换行/命名）。
- `tools/check_cortex_m_syntax.ps1`：108 文件 0 失败（含单核/多核启动关机内核）。
