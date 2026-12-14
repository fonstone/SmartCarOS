# Cortex-R 移植指南

> Cortex-R 是硬件相关端口，必须在目标板/交叉工具链上验证。本仓库提供
> AArch64/AVR8/Kalray 三个已验证端口；Cortex-R 按以下清单落地。

## 1. 目录

```
pkg/arch/cortex_r/
├── ee.h  ee_conf.h  ee_internal.h
├── ee_platform_types.h
├── ee_arch_compiler_gcc.h
├── ee_hal.h
├── ee_hal_internal.h
├── ee_hal_internal_types.h
├── ee_get_kernel_and_core.h
├── ee_cortex_r_start.S
├── ee_cortex_r_ctx.S
├── ee_cortex_r_cstart.c
├── ee_cortex_r_int.c
├── ee_cortex_r_system_timer.c
├── ee_pull.mk  ee_arch_cfg.mk  ee_arch_compiler_gcc.mk  ee_arch_rules.mk
└── soc/<soc>/...
```

## 2. 类型与 HAL

- `OsEE_reg`/`OsEE_stack` = `uint32_t`；`OSEE_STACK_ALIGN_SIZE` = 8。
- `OsEE_CTX`：`r4-r11 + lr + spsr + sp`（ARMv7-R callee-saved）。
- `OsEE_SCB`：`p_tos`；`OsEE_SDB`：`p_bos + stack_size`。
- 临界区：`cpsid i` / `cpsie i`，`osEE_hal_begin/end_nested_primitive` 保存/恢复 CPSR。
- ISR2：GIC 或 VIC 入口 → `osEE_activate_isr2`；IRQ 返回边界调用
  `osEE_change_context_from_isr2_end`。

## 3. 上下文切换

必须实现（AAPCS，r0=p_to_tdb, r1=p_to_scb, r2=p_from_scb）：

| 函数 | 行为 |
| --- | --- |
| `osEE_hal_save_ctx_and_restore_ctx` | push r4-r11/lr；from_scb->p_tos=sp；sp=to_scb->p_tos；pop r4-r11,pc |
| `osEE_hal_save_ctx_and_ready2stacked` | push；from_scb->p_tos=sp；sp=to_scb->p_tos；b `osEE_scheduler_task_wrapper_run` |
| `osEE_hal_restore_ctx` | sp=to_scb->p_tos；pop r4-r11,pc |
| `osEE_hal_ready2stacked` | sp=to_scb->p_tos；b `osEE_scheduler_task_wrapper_run` |
| `osEE_hal_terminate_ctx` | sp=term_scb->p_tos；pop r4-r11,lr；bx kernel_cb |

## 4. 系统定时器

- Cortex-R 通常有私有定时器或全局定时器；实现
  `osEE_hal_initialize_system_timer` / `osEE_hal_stop_system_timer`。
- 定时中断回调 `osEE_counter_increment(p_currCore->p_cdb->p_sys_counter_db)`。
- 丢失 tick 恢复：循环比较当前计数与 timeout，补 increment + lost_ticks。
- `osEE_tp_hal_get_tick`/`osEE_trace_hal_get_tick` 可复用同一自由运行计数器。

## 5. 启动

1. 复位向量：`cpsid i`、设置各模式栈、取核 ID。
2. `bl osEE_C_init`：清 BSS、拷 data、调用 `osEE_os_init`。
3. 配置 VBAR/中断控制器/系统定时器。
4. `StartOS` → 首个就绪任务 → 上下文切换。

## 6. 多核（如 Cortex-R52）

- `osEE_mc_hal_start_core`：写核启动寄存器并释放从核。
- `osEE_mc_hal_signal_core`：GIC SGI 或 SoC IPI。
- `osEE_rpc_hal_signal_core`：RPC 中断。
- `OSEE_GET_CURR_CORE_OVERRIDE` 用 MPIDR 低 8 位映射到 CCB/CDB。

## 7. 验证清单

- [ ] 最小空内核链接进目标镜像。
- [ ] BSS 清零/数据拷贝正确。
- [ ] 首个任务切换、抢占、ChainTask、TerminateTask。
- [ ] SysTick/私有定时器 tick 与 Alarm。
- [ ] ISR1/ISR2 嵌套与返回调度。
- [ ] MPU 区域切换与 ProtectionHook。
- [ ] 多核 StartCore/ShutdownAllCores/RPC（若为多核 SoC）。
- [ ] `tools/check_syntax.ps1` 对 Cortex-R C 文件通过（交叉编译）。
- [ ] `nm` 核验上下文/向量符号。
