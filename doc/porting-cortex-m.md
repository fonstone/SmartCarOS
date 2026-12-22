# Cortex-M 体系与 HAL 实现

> 本文记录 `pkg/arch/cortex-m/` 的落地结构、HAL 契约与 SoC 适配约定。
> Cortex-M 端口以 ARMv7-M/ARMv8-M 为范本，覆盖 S32K1xx/S32K3xx/S32Gxx/hi7xxx/hc32f4xx。

## 1. 目录与分层

```
pkg/arch/cortex-m/
  ee_cortex_m_start.S              复位向量、MSP、osEE_C_init、FPU/VTOR
  ee_cortex_m_ctx.c                OsEE_CTX 初始化/检查辅助
  ee_cortex_m_ctx_hal_internal.S   上下文保存/恢复宏与 HAL 汇编入口
  ee_cortex_m_change_context.c     change_context / ISR2 end / terminate 栈回收
  ee_cortex_m_irq_asm.S            异常入口与 ISR 分发汇编桩
  ee_cortex_m_int.c                NVIC/异常配置、ISR1/ISR2 分发
  ee_cortex_m_irqstub.c            ISR1/ISR2 通用 stub
  ee_cortex_m_irq.h/.c             NVIC/SCB/SysTick 寄存器封装
  ee_cortex_m_system_timer.c       SysTick 与 STM 丢失 tick 恢复
  ee_cortex_m_systick.h            SysTick 寄存器 API
  ee_cortex_m_cstart.c             C 运行库初始化、kernel_data_init、StartOS
  ee_cortex_m_ipl_hal_internal.h   BASEPRI/PRIMASK 与 virt→hw 优先级
  ee_cortex_m_swfrt.h/.c           自由运行计数器与 TP/ARTI/DFX tick
  ee_cortex_m_dfx.c                寄存器转储、帧指针回溯、DWT 周期计数
  ee_cortex_m_mp_internal.h/.c     MPU/OS-Application HAL 公共接口
  ee_cortex_m_spinlock_hal.h       LDREX/STREX 自旋锁
  ee_cortex_m_sema42.h             SEMA42 硬件信号量
  ee_cortex_m_mc_hal_internal.c    多核信号/启动 HAL 弱默认
  ee_cortex_m_tp_hal_internal.h    时序保护 HAL 钩子
  ee_hal.h / ee_hal_internal.h / ee_platform_types.h / ee_arch_override.h
  Os_MemMap.h                      OS_START_SEC_* → Lib_MemMap 映射
  compilers/{gcc,bisheng,ghs}/     编译器工具链规则
  ISA/{armv7-m,armv8-m,nxp-s32k1xx}/  MPU/子架构驱动
  soc/{s32k1xx,s32k3xx,s32gxx,hi7xxx,hc32f4xx}/
```

## 2. 上下文布局

`OsEE_CTX`（C 结构定义于 `ee_hal_internal_types.h`，汇编 EQUATES 位于
`ee_cortex_m_ctx_hal_internal.S` 开头）：

```
offset 0..28   R4-R11
offset 32      LR
offset 36      xPSR
offset 40      SP
offset 44      CONTROL
offset 48..111 S16-S31（OSEE_CORTEX_M_USE_FPU 时）
```

Cortex-M 异常进入时硬件自动压栈 r0-r3/r12/LR/PC/xPSR，OS 只保存/恢复
callee-saved 寄存器与 xPSR/SP/CONTROL。汇编提供 `osEE_hal_save_vcontext_m`、
`osEE_hal_save_ctx_and_restore_ctx`、`osEE_hal_restore_ctx`、
`osEE_hal_save_ctx_and_ready2stacked`、`osEE_hal_ready2stacked`、
`osEE_hal_terminate_ctx`，以及别名 `osEE_arch_restore_ctx` /
`osEE_arch_ready2stacked`。

## 3. 临界区与中断

- PRIMASK：`osEE_hal_disableIRQ/enableIRQ/suspendIRQ/resumeIRQ`；
- BASEPRI：`osEE_hal_set_ipl/prepare_ipl` 与 `OSEE_SET_IPL`；
- 虚拟优先级到硬件优先级：`OSEE_ISR2_VIRT_TO_HW_PRIO`，优先级位宽默认 4 位；
- NVIC：`osEE_cortex_m_nvic_set_pri/enable_irq/disable_irq/set_pending`；
  系统异常（SysTick/PendSV/MemManage 等）通过 `osEE_cortex_m_exception_*`；
- ISR2 配置：`osEE_cortex_m_configure_isr(source_id, priority, enabled)`；
  source_id < 16 为系统异常，否则为外部 IRQ（source_id - 16）。

## 4. 系统定时器与 SWFRT

- SysTick 版：`osEE_cortex_m_systick_set_period/enable_int/start`，
  `osEE_cortex_m_system_timer_init/handler` 驱动系统 Counter；
- STM 版（S32K3xx/S32Gxx/hi7xxx）：`osEE_cortex_m_st_get_cnt/set_cmp`，
  handler 内循环补偿丢失 tick 并累加 `lost_ticks`；
- FTM 版（S32K1xx）：`ee_ftm_soc_internal.c` 的 FTM0-7 基址与 PCC 门控 LUT；
- TIM6 版（HC32F4xx）：`ee_cortex_m_tim_soc_internal.c` 的 TIM6U1-U4 基址、
  `PWC_FCG2` 时钟掩码与 `MAX_PERIOD` 表；
- SWFRT：`ee_cortex_m_swfrt.c`，默认读取 DWT CYCCNT，SoC 可强覆盖
  `osEE_soc_swfrt_get_current_time` 读取 STM CNT，供 TP/ARTI/DFX 使用。
- SysTick handler 在每次 tick 调用 `osEE_tp_tick`、系统栈监控与 ARTI ISR 事件；
  HardFault 路径在保护入口/DFX 快照前检查异常栈上下文。

## 5. MPU 与多核

- ARMv7-M PMSAv7 与 ARMv8-M PMSAv8 寄存器驱动位于 `ISA/armv7-m`、
  `ISA/armv8-m`；`ISA/nxp-s32k1xx` 提供 S32K1xx 集成；
- `ee_cortex_m_mp_internal.c` 实现 kernel 期望的 `osEE_hal_mp_setup_ranges`、
  `osEE_hal_mp_setup_app_ranges`、`osEE_hal_mp_run_task_func` 等弱默认；
- 多核互斥：`ee_cortex_m_spinlock_hal.h`（LDREX/STREX）与
  `ee_cortex_m_sema42.h`（SEMA42 租约锁）；多核 SoC 提供强符号 HAL；
- S32K3xx/S32Gxx：MSCM IIRQ 通过 `OSEE_MSCM_IRCPN_IGRM/ISRM` 发包与应答；
  MC_ME 负责从核配置与触发启动；`OSEE_GET_CURR_CORE_OVERRIDE` 选择 per-core
  CDB。

## 6. SoC 平台约定

每个 SoC 目录均有 `CMakeLists.txt`、`ee_cortex_m_soc_override.h`、MCU 向量表
头文件及外设实现；每个 `.c` 文件使用
`#if defined(OS_EE_ARCH_CORTEX_M_<SOC>) ... #else #error Unsupported SOC! #endif`
编译期隔离。外设基址/时钟门控/最大周期 LUT 置于
`OS_START_SEC_CONST` / `Os_MemMap.h` 分节中。32 位 tick 约束在
`ee_platform_types.h` 中对 `OSEE_TICK_TYPE_IS_UINT64` 直接 `#error` 拒绝。

## 7. 启动顺序

1. `ee_cortex_m_start.S`：`cpsid i`、清寄存器、取核 ID、设 MSP 为
   `osee_core0_sys_stack_bottom`、`bl osEE_C_init`、初始化 FPU/VTOR、`bl main`；
2. `osEE_C_init`：清 BSS/拷 data → `osEE_kernel_data_init` →
   `osEE_protection_init` / 系统/ISR/异常栈上下文注册 → `osEE_cortex_m_mpu_init` →
   `osEE_cortex_m_soc_init` → `osEE_cortex_m_int_init`；
   ISR 分发在进入/退出时分别打点 TP、ARTI 与 ISR 栈监控；
3. `osEE_cpu_startos`：`osEE_std_cpu_startos` → 中断配置 → 系统定时器启动；
4. `StartOS`：五态校验 → 多核三屏障 → 主核 `StartupHook`/自动启动（Alarm/ST/Task）
   与从核模式校验 → IOC 初始化 → Idle 启动；`ShutdownOS` 按计数器/Alarm/ST/任务/
   资源/自旋锁/应用清理 → `ShutdownHook` → 关机屏障 → `osEE_cpu_shutdown` 停机。
   Cortex-M 在 `ee_cortex_m_cstart.c` 提供强符号 `osEE_hal_nop`（NOP）、
   `osEE_hal_sleep`（WFI）与 `osEE_cpu_shutdown`（关中断后 WFI 循环）。

## 8. 验证

执行 `powershell -ExecutionPolicy Bypass -File tools/check_cortex_m_syntax.ps1`，
在主机 gcc 下对核心 C、ISA 与 5 个 SoC C 文件执行
`gcc -std=c99 -Wall -Wextra -Wno-unused-parameter -DOS_EE_BUILD -fsyntax-only`，
共 119 个文件，0 失败。
