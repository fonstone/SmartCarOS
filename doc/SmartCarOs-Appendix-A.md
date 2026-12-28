# SmartCarOs 附录 A：arch 与 kernel/{oo,std} 实现细节

> 本文把附录 A 的要求落到当前仓库的实际文件与函数上。`kernel/std` 先于
> `kernel/oo` 可用，`oo` 通过 `pkg/std/kernel/ee_std.h`（由 `ee_kernel.h` 引入）
> 使用标准支撑层；`arch/` 只提供 HAL 契约与上下文切换汇编。

## A.1 kernel/oo —— AUTOSAR 语义层

### A.1.1 目录与分层

`pkg/kernel/oo` 在保留 ERIKA 既有内核实现（`ee_oo_*.c`）的同时，按对象提供
统一的四层文件命名：

```
ee_os_<obj>_types_api.h       对外可见类型
ee_os_<obj>_types_kernel.h    内核内部类型（引入 OsEE_CCB/TDB/TCB 等）
ee_os_<obj>_api.[ch]          公开包装层（OSEE_WRAP -> osEE_<Obj>_implement）
ee_os_<obj>_kernel.[ch]       内核行为层（osEE_oo_<Obj>）
```

已归档的对象：`task / scheduler / irq / resource / spinlock / event / counter /
alarm / st / mc / ioc / access_and_owner / protection_hook / osa / start_and_down`。
新增文件全部登记在 `pkg/kernel/oo/ee_pull.mk` 与 `ee_oo_cfg.mk`。

调用链（以任务激活为例）：

```
ActivateTask 的包装链：
  OSEE_WRAP(TaskActivate)            ee_os_task_api.c
    -> osEE_oo_TaskActivate          ee_os_task_kernel.c
      -> ActivateTask                ee_oo_api_osek.c（既有内核实现）
        -> osEE_begin_primitive()    ee_kernel.h
        -> osEE_scheduler_task_activated(...)
        -> osEE_end_primitive(flags)
```

`OSEE_WRAP(api)` 在 `ee_os_*_api.h` 中定义为 `osEE_##api##_implement`，
因此所有对外符号都具备统一的 `_implement` 入口；可选对象以
`OSEE_HAS_RESOURCES / OSEE_HAS_EVENTS / OSEE_HAS_SPINLOCKS / OSEE_HAS_IOC /
OSEE_HAS_SCHEDULE_TABLES / OSEE_HAS_TIMING_PROTECTION` 等门控。

### A.1.2 每核 CCB

`pkg/kernel/oo/ee_kernel_types.h` 的 `OsEE_CCB` 在保留既有字段的同时补齐
附录要求的运行期中枢字段：

- `p_curr`：当前任务 TDB；
- `p_curr_app`：当前 OS-Application（`OSEE_HAS_CURR_APP`，保护开启时自动定义）；
- `rq` / `p_free_sn`：本核就绪队列与空闲调度节点池；
- `os_context`：Task/ISR2/Hook 上下文，供服务合法性检查使用；
- `s_isr_all_cnt` / `s_isr_os_cnt` / `d_isr_all_cnt`：中断屏蔽嵌套计数；
- `p_cdb`：所属 CDB，供激活包装切换 MPU/MMU 区域；
- `p_lock`：多核核心锁；`p_next`：跨核避免重复调度队列的可选链接。

动态初始化路径 `pkg/std/arch/ee_std_hal_init.c` 与 Kalray 的
`pkg/arch/kalray_k1/ee_hal_init.c` 在 `osEE_os_init()` 中初始化这些新字段。

### A.1.3 服务进入/退出对称结构

`pkg/kernel/oo/ee_kernel.h` 中的 `osEE_begin_primitive()` /
`osEE_end_primitive()` 保持对称：

```c
LOCAL_INLINE FUNC(OsEE_reg, OS_CODE) osEE_begin_primitive(void)
{
#if (defined(OSEE_HAS_TIMING_PROTECTION))
    osEE_tp_handle_interarrival();
#endif
    return osEE_hal_begin_nested_primitive();
}
```

`osEE_end_primitive(flags)` 调用 `osEE_hal_end_nested_primitive(flags)`，
调度重判定由上层在退出原语后完成。`osEE_tp_handle_interarrival()` 在
`pkg/kernel/oo/ee_oo_tp.c` 中实现：读取当前任务，检查到达间隔预算，超限时
统一走 `osEE_ar_call_protection_error(E_OS_PROTECTION_ARRIVAL)`。

错误处理约定不变：API 层先做参数/上下文权限校验并设置 `OSServiceId_*`，
失败时调用 `osEE_call_error_hook()`；保护类错误统一汇聚到
`osEE_ar_call_protection_error()`（`ee_oo_protection.c`）。

### A.1.4 可选对象实现位置

- 中断、资源、事件、Counter、Alarm 的既有实现保留在
  `ee_oo_api_osek.c`、`ee_oo_counter.c`、`ee_oo_alarm.c`；
- 启动/关机：`ee_os_start_and_down_kernel.*`（`ee_oo_api_osek.c` 的
  `StartOS`/`ShutdownOS`/`GetActiveApplicationMode` 转发到内核层）：
  - KDB 扩展 `osState/ar_core_mask/ar_shutdown_mask/ar_num_core_started/activeAppMode/
    start_barrier_1..3/shutdown_barrier/initError`；CCB 扩展 `coreState/idle_halt_enable`；
  - `OsEE_barrier_t` 双位图屏障（`enter_mask/exit_mask/wait_mask/p_synch_cb`），
    `osEE_sync_cores` 支持回调与跨轮复用；
  - `osEE_kernel_data_init`、`osEE_ccb_data_init`、`osEE_kcb_data_init`、
    `osEE_idle_task_init` 完成数据初始化；`osEE_StartOS_checks`、
    `osEE_StartOS_get_real_mode`、`osEE_autostart_all`、`osEE_shutdown_os_extra`
    覆盖启停全部阶段；`ControlIdle` 与 `osEE_idle_task_func` 管理 Idle 低功耗与抢占点；
  - 关机按计数器→Alarm/Schedule Table→任务→Resource/Spinlock→OS-Application→
    ShutdownHook→多核屏障→CPU 停机顺序执行；`ShutdownAllCores` 广播跨核关机信号。
- Spinlock：`ee_oo_spinlock.*`（BMC CAS + 每任务锁栈 + LIFO 校验）；
- Schedule Table：`ee_oo_schedule_table.*`（`OSEE_HAS_SCHEDULE_TABLES`）；
- 多核启动/关机与 RPC：`ee_oo_multicore.*`、`ee_oo_rpc.*`；
- IOC：`ee_oo_ioc.*`（`OSEE_HAS_IOC`）；
- 访问与所有者检查、保护钩子、OS-Application：`ee_oo_protection.*`。
  其中 `OsEE_AppDB/OsEE_AppCB` 实现应用状态机与终止/重启清理，ACL 对象表提供
  `CheckObjectAccess/CheckObjectOwnership/CheckTaskMemoryAccess/CheckISRMemoryAccess`，
  可信函数支持上下文切换、优先级上限、嵌套计数与跨核拒绝，外设通道提供
  `Read/Write/ModifyPeripheral8/16/32`；`ee_std_mp.c` 在任务切换时更新应用上下文并
  配置 MPU/PMP 区域，栈监控补充轻量/全量扫描。
- 内存保护验收：`tests/host/test_os_memory_protection.c` 覆盖 H1–H5（应用/ACL、
  可信函数、MMU/SMMU/MPU/PMP、外设保护、栈监控）。

## A.2 kernel/std —— 可移植内核支撑层

### A.2.1 文件与职责

```
pkg/std/kernel/
  ee_std.h                           std 收集头（oo 经 ee_kernel.h 引入）
  ee_std_get_kernel_and_core.h      KDB/CCB/CDB 获取、内核锁、核锁、逻辑/物理核映射
  ee_std_change_context.[ch]        标准上下文切换 + HAL 声明 + 覆盖点
  ee_std_activation_cb.[ch]         任务运行/恢复包装、未终止任务、Idle 包装
  ee_std_init_stack.[ch]            栈哨兵（0xA5..）填充与系统栈处理
  ee_std_stack_monitoring.[ch]      软件栈溢出检测、峰值统计
```

### A.2.2 内核/核对象获取与锁

`ee_std_get_kernel_and_core.h` 提供：

- `osEE_get_kernel()` → `&KDB`（同时以 `osEE_kdb_var` 别名暴露）；
- `osEE_get_curr_core()` / `osEE_get_core(core_id)`：单核返回 `&CDB`，
  多核按核号索引，`OSEE_GET_CURR_CORE_OVERRIDE` 可由 arch 用专用寄存器实现；
- `osEE_lock_kernel()` / `osEE_unlock_kernel()`：单核编译为空操作，多核对
  `KDB.p_lock` 自旋；
- `osEE_lock_core()` / `osEE_unlock_core(p_cdb)`：单核空操作，多核对
  `p_cdb->p_ccb->p_lock` 自旋；另提供 `*_core_id`、`lock_and_get_*` 便捷接口。

保护粒度：本核 RQ/SN/EN 池用 core 锁；跨核共享对象用 kernel 锁。
各 arch 的 `ee_get_kernel_and_core.h` 已收敛到 std（Kalray 多核端口保留其
专用 `KDB_WL/KDB_WJ` 实现）。

### A.2.3 标准上下文切换

`ee_std_change_context.c` 保持状态驱动：

- 目标任务 `OSEE_TASK_READY_STACKED`：`osEE_hal_save_ctx_and_restore_ctx`
  恢复现场；
- 首次运行：`osEE_hal_save_ctx_and_ready2stacked` 构造新栈帧；
- `osEE_change_context_from_task_end` 不再保存现场，调用
  `osEE_hal_restore_ctx` 或 `osEE_hal_ready2stacked`；
- `from_isr2_end` 由各 arch 汇编/中断控制器实现。

覆盖点：

| 覆盖宏 | 作用 |
| --- | --- |
| `OSEE_KERNEL_CHANGE_CONTEXT_FROM_RUNNING_OVERRIDE` | arch 提供上下文切换实现 |
| `OSEE_KERNEL_TERMINATE_ACTIVATION_OVERRIDE` | arch 提供任务终止回调 |
| `OSEE_KERNEL_IDLE_TASK_START_OVERRIDE` | arch 提供 Idle 启动序列 |
| `OSEE_STACK_CHECK_OVERFLOW_OVERRIDE` | arch 提供 `osEE_hal_stack_check_overflow` |
| `OSEE_GET_CURR_CORE_OVERRIDE` | arch 用专用寄存器提供当前核映射 |

### A.2.4 任务激活包装与未终止任务

`ee_std_activation_cb.c` 统一入口：

```c
void osEE_scheduler_task_restore_status(OsEE_CCB *p_ccb, OsEE_TDB *p_tdb_to)
{
#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || (defined(OSEE_HAS_SERVICE_PROTECTION))
    osEE_hal_mp_setup_ranges(p_cdb, p_tdb_to);
#endif
    p_tdb_to->p_tcb->status = OSEE_TASK_RUNNING;
    osEE_task_time_start(p_tdb_to);
    osEE_scheduler_task_check_app_restart(p_tdb_to);
    osEE_scheduler_task_prehook(p_ccb, p_tdb_to);
    osEE_stack_monitoring(p_ccb);
}
```

`osEE_scheduler_task_wrapper_run()` 调用上述恢复入口，按 Idle/任务优先级
设置 IPL（Idle 打开中断），调用 `task_func`（保护模式下经
`osEE_hal_mp_run_task_func`）；若任务体意外返回，进入
`osEE_oo_task_not_terminated()`（SWS_Os_00069/00368/00369/0070）：

1. 进入嵌套临界区，停止当前任务计时；
2. ISR2 检查 `osEE_check_disableint` → `E_OS_DISABLEDINT`；
   非 ISR2 任务 → `E_OS_MISSINGEND`；
3. `osEE_release_all_m()` 自动释放残留 Resource/Spinlock 并上报
   `E_OS_RESOURCE` / `E_OS_SPINLOCK`；
4. 调用 `osEE_terminate_activation()` 通过
   `OSEE_KERNEL_TERMINATE_ACTIVATION_CB` 终止激活。

### A.2.5 栈初始化与监控

`ee_std_init_stack.c` 使用 64 位哨兵 `0xA5A5A5A5A5A5A5A5ULL`
（`OSEE_FILL_PATTERN`）填充任务栈，并在 `p_bos` 写入 0 边界标记；系统/Idle
栈共享 StartOS 栈，只重置峰值计数而不覆盖活动栈帧。动态任务创建
`osEE_hal_hdb_init()` 在分配栈后立即调用 `osEE_std_init_stack()`。

`ee_std_stack_monitoring.c` 的溢出判定（向下生长）：

- `sp < p_tos || sp > p_bos`；
- 或栈顶 `OSEE_STACK_CHECK_NUMBER`（16）个哨兵字被改写；
- 支持 `OSEE_STACK_CHECK_OVERFLOW_OVERRIDE` 替换
  `osEE_hal_stack_check_overflow()`；
- 峰值由 `osEE_hal_get_stack_usage()` 从低地址扫描第一个非哨兵字得到，
  记录到 `OsEE_SCB::stack_usage`（`OsEE_SCB` 已在
  aarch64/avr8/kalray 的 `ee_hal_internal_types.h` 中扩展该字段）；
- 溢出统一上报 `E_OS_STACKFAULT`（保护开启时走
  `osEE_ar_call_protection_error`）。

## A.3 arch（HAL）落地

当前已验证端口：`pkg/arch/aarch64`、`pkg/arch/avr8`、`pkg/arch/kalray_k1`。
HAL 必须提供以下契约（std/oo 只调用这些符号）：

- 临界区：`osEE_hal_begin_nested_primitive` /
  `osEE_hal_end_nested_primitive`（保存/恢复中断状态）；
- 中断/IPL：`osEE_hal_suspendIRQ/resumeIRQ`、`enableIRQ/disableIRQ`、
  `set_ipl/prepare_ipl`；
- 上下文切换（AAPCS 约定：`p_to_tdb, p_to_scb, p_from_scb`）：
  `osEE_hal_save_ctx_and_restore_ctx`、`osEE_hal_save_ctx_and_ready2stacked`、
  `osEE_hal_restore_ctx`、`osEE_hal_ready2stacked`、`osEE_hal_terminate_ctx`；
- 核号/核锁：`osEE_get_curr_core_id`、多核 `osEE_hal_spin_lock/unlock`；
- 可选覆盖：通过 A.2.3 的 `OSEE_*_OVERRIDE` 宏替换标准实现。

`ee_get_kernel_and_core.h` 在 aarch64/avr8 中已改为包含
`ee_std_get_kernel_and_core.h`；Kalray 保留其专用多核描述符访问。
Cortex-R 移植的 HAL/上下文/定时器/多核清单见 `doc/porting-cortex-r.md`。

## A.4 验证

- `tools/check_syntax.ps1`：LIB/BSW/drivers 全量语法检查 + 14 个 OS 启动/关机内核
  源文件在 `tests/host/os_arch` 主机配置下语法检查（83 + 14 文件，0 失败）；
- OS 扩展文件在 `build/tmpinc/ee_oscfg.h`（单核）与
  `build/tmpinc_mc/ee_oscfg.h`（多核含全局调度）配置桩下用
  `gcc -std=c99 -Wall -Wextra -DOS_EE_BUILD -fsyntax-only` 验证，
  `kernel/std` 与新增 `ee_os_*` 对象层均 0 失败；
- `tools/check_cortex_m_syntax.ps1`：核心+ISA+5 SoC 与启动/关机内核源文件在
  单核/多核 Cortex-M 配置下共 108 文件，0 失败；
- 主机测试 `tests/host/test_os_startup.c`：I1–I4 共 8 项用例（状态机/数据初始化、
  StartOS 屏障/自动启动/钩子/检查失败/CPU 启动失败、Shutdown 清理/非法状态、
  ControlIdle/Idle 循环、应用模式解析）在 WSL gcc 与 ASan/UBSan 下通过；
  另在多核测试配置下验证三屏障/模式冲突/关机屏障与 ShutdownAllCores 跨核信号。


### A.1.5 多核实现与验收（补充）

- 类型：`CoreMaskType` 为 `uint32_t`，提供 `OS_CORE_ID_0`、`OS_CORE_ID_MASTER`、
  `OS_CORE_MAX_NUM`；`OsEE_RpcRequestType` 含 service/param1/param2/result/
  completed/out_value/used，`OsEE_ActionQueue_t` 与 `OsEE_RpcQueue_t` 位于 CCB。
- 多核启动：`StartCore` 仅主核可调用，校验核号与状态并同步 KDB/KCB 核掩码与
  计数；`StartNonAutosarCore` 维护 `not_ar_core_mask`；`ShutdownAllCores` 设置
  `global_shutdown_flag`/`init_error`、广播关机信号并汇合关机屏障。
- 安全点：`ee_oo_rpc.c` 提供白名单 5 服务、队列满 `E_OS_CORE`、入队成功
  `E_OS_SYS_RPC_REQUEST_PENDING`；`ee_oo_multicore.c` 的 `osEE_do_action_async`
  在调度点、计数器 tick、中断退出与 Idle 消费 RPC 与异步动作。
- HAL：`ee_std_change_context.c` 提供通用弱默认自旋锁/信号/启动；Cortex-M
  `ee_cortex_m_mc_hal_internal.c` 与 `ee_cortex_m_int.c` 提供递归锁与 ISR 安全点；
  AArch64 `ee_aarch64_int.c` 实现 GICv2 SGIR SGI、递归锁、启动钩子与通知处理。
- 验证：`tests/mc/test_os_multicore.c` 三核主机测试 7 项通过（ASan/UBSan）；
  `tests/host` 122 项通过；Cortex-M 语法 121 文件 0 失败；`check_standard.ps1`
  扫描 447 文件 0 违规。
