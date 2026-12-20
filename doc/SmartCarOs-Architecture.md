# SmartCarOs 架构说明

## 1. 分层

```
应用 / OEM 组件
        │
┌───────┴─────────────────────────────────────────────────────────────┐
│ BSW 服务层    EcuM  BswM  StbM  Tm  IoHwAb  WdgM  Dfs  Det  SchM     │
├─────────────────────────────────────────────────────────────────────┤
│ BSW 通信栈    PduR  Com  ComM  IpduM  ComXf                          │
│               CAN: Can/CanIf/CanSM/CanTp/CanNm/CanTSyn/CanTrcv       │
│               LIN: Lin/LinIf/LinSM/LinTp/LinNm/LinTrcv               │
│               ETH: Eth/EthIf/EthSM/EthTSyn/EthFw/TcpIp/SoAd/SomeIp   │
│                    LdCom/Dds/DoIP                                    │
│               NM:  Nm/CanNm/UdpNm/LinNm/J1939Nm/J1939Rm/OsekNM/Pnc   │
├─────────────────────────────────────────────────────────────────────┤
│ BSW 诊断栈    Dcm  Dem  FiM  Dlt  J1939Dcm                           │
│ BSW 存储栈    NvM  MemIf  Fee  Ea  Vbl  Fls  Eep                      │
│ BSW 安全栈    CryIf  Csm  KeyM  SecOC  Fvm  IdsM  E2E  Crypto        │
│ BSW 标定监控  Xcp  Scm                                                │
│ MCAL          Dio  Adc  Spi  Gpt                                      │
├─────────────────────────────────────────────────────────────────────┤
│ LIB           libc(qn_*)  BMC  MemMap                                 │
├─────────────────────────────────────────────────────────────────────┤
│ OS            kernel/oo（AUTOSAR 对象）  kernel/std（可移植支撑）      │
│               arch/{aarch64,avr8,kalray_k1,cortex-m}  drivers/{mmu,smmu} │
└─────────────────────────────────────────────────────────────────────┘
```

## 2. 关键数据流

### 2.1 信号发送

```
应用 → Com_SendSignal(signal, value)
     → 位打包写 I-PDU 影子缓冲
     → 事件型立即 Com_TriggerIPDUSend / 周期型 Com_MainFunctionTx
     → PduR_ComTransmit(pdu)
     → 路由表 PDUR_DEST_CANIF
     → CanIf_Transmit → Can_Write(HOH)
     → Can_MainFunction_Write（硬件/HAL）
     → CanIf_TxConfirmation → PduR → Com_TxConfirmation
```

### 2.2 信号接收

```
Can_MainFunction_Read / 中断 → CanIf_RxIndication(Hoh)
     → PduR_CanIfRxIndication(pdu)
     → 路由表：COM / SECOC / CANTP / DCM
     → Com_RxIndication（解包）或 CanTp（重组）→ Dcm_RxIndication
```

### 2.3 诊断

```
测试仪 → CAN → CanIf → PduR → CanTp（SF/FF/CF 重组）
       → PduR_CanTpRxIndication → Dcm_RxIndication
       → DSL/DSD/DSP 服务分发（0x10/0x22/0x27/0x2E/0x31/0x34…）
       → 响应 PduR_DcmTransmit → CanTp（分段）→ CanIf → CAN
```

### 2.4 存储

```
NvM_WriteBlock → 标准/立即 job 队列
     → NvM_MainFunction（写镜像 → CRC → MemIf_Write → 回读校验 → 冗余）
     → MemIf 按 DeviceId 路由 → Fee（磨损均衡/GC）或 Ea（实例轮转）
     → Fls/Eep
```

### 2.5 安全与加密

```
发送保护：应用/Com → E2E_ProtectState（计数器+CRC/CMAC）
       → SecOC_Transmit（Fvm_GetAndIncrement 新鲜度 + Csm_SecOcGenerateMac）
       → CryIf_MacGenerateAlg（KeyMap→驱动表→Crypto 软件/硬件驱动）
       → PduR/CanIf
接收校验：PduR → SecOC_RxIndication（MAC 常时间比较 + Fvm 滑动窗口/maxFreshGap）
       → 失败：IdsM_ReportEvent → Dem 故障 / Dlt 日志 / FiM 抑制
       → 通过：Com_RxIndication → E2E_CheckState（连续性/lost 状态机）
密钥管理：KeyM_SetKey/ReplaceKey → 非活动代次块加密写入+CMAC+回读校验 → 切换有效代
       → RAM 密钥槽（受保护、使用后清零）；LoadKey 按 accessMask 校验后解密恢复
```

### 2.6 标定与监控

```
标定/采集：标定工具 → Xcp_Hal_Transmit ↔ Xcp_CanRxIndication/Xcp_EthRxIndication
       → 会话/资源/诊断互斥保护 → 标定页/MTA/内存区域读写
       → DAQ 周期计时或 Xcp_Daq_TriggerEvent 采样 → DTO（可选时间戳）
       → PGM 暂存区 PROGRAM → CRC32 校验 → A/B 切换有效区（旧区保留）
监控采集：OS 钩子/Scm_Hal_* → CPU/任务/ISR/栈/调度统计 → 阈值 Dlt/Dem 告警
       → NvM 峰值/故障保存；Scm_BindXcp 注册只读指标区供 XCP 实时读取
```

## 3. BSW 模块约定

- 每模块 `api/<Mod>.h` + `src/<Mod>.c`，配置常量集中在 `Bsw_Config.h` 或模块内部静态表。
- 公开 API 返回 `Std_ReturnType`；参数错误经 `Det_ReportError`。
- 所有模块可独立编译，主机 gcc 验证；无动态内存、无 OS 头依赖。
- 与 OS 的边界：`SchM` 提供主函数调度与互斥区；`Scm` 通过弱 HAL 钩子读取 OS 指标。

## 4. OS 层

- `pkg/kernel/oo`：任务状态机（SUSPENDED/READY/READY_STACKED/WAITING/RUNNING/CHAINED）、
  优先级就绪队列、Resource(IPCP)/Event/Counter/Alarm、动态 API、信号量。
- `pkg/kernel/oo/ee_os_start_and_down_kernel.*`：OS 五态状态机
  （UNINITIALIZED/INITIALIZED/STARTING/STARTED/SHUTDOWN）、KDB/CCB/TCB/SN/Idle
  初始化、多核双位图三启动屏障与关机屏障、应用模式 DONOTCARE/默认/冲突解析、
  StartupHook/ShutdownHook、分级关机清理（计数器/Alarm/Schedule Table/任务/资源/自旋锁/
  OS-Application）、ControlIdle 与 Idle 低功耗循环；`StartOS`/`ShutdownOS` 保持原签名。
- `pkg/kernel/oo/ee_oo_multicore.c`：多核核状态/`StartCore`/`StartNonAutosarCore`/
  `ShutdownAllCores`，关机信号通过 HAL 弱钩子广播并汇入 `ShutdownOS`。
- `pkg/kernel/oo/ee_oo_spinlock.*`：多核自旋锁（BMC CAS + 任务锁栈 + LIFO 校验），
  以 `OSEE_HAS_SPINLOCKS` 门控。
- `pkg/kernel/oo/ee_oo_schedule_table.*`：调度表状态机（到期点推进、Next/Sync/Async、
  重复表），由 Counter tick 驱动，以 `OSEE_HAS_SCHEDULE_TABLES` 门控。
- `pkg/kernel/oo/ee_oo_ioc.*`：核间通信环形队列（发送/接收/统计/清空），
  以 `OSEE_HAS_IOC` 门控。
- `pkg/std/kernel/ee_std_get_kernel_and_core.h`：KDB/CCB/CDB 获取、内核锁/核锁标准实现。
- `pkg/std/kernel/ee_std_activation_cb.[ch]`：任务激活包装、未终止任务兜底、Idle 包装。
- `pkg/std/kernel/ee_std_init_stack.[ch]`：0xA5 哨兵栈初始化与系统栈处理。
- `pkg/std/kernel/ee_std_stack_monitoring.*`：0xA5 哨兵、溢出检测、峰值统计（`OsEE_SCB::stack_usage`）。
- `pkg/std/ee_std.h`：std 收集头，`kernel/oo` 经 `ee_kernel.h` 使用。
- `pkg/kernel/oo/ee_os_<obj>_{types_api,types_kernel,api,kernel}.*`：
  对象分层（task/scheduler/irq/resource/spinlock/event/counter/alarm/st/
  mc/ioc/access_and_owner/protection_hook/osa/start_and_down），
  统一 `OSEE_WRAP` → `osEE_<Obj>_implement` → `osEE_oo_<Obj>` 调用链。
- 详细实现与代码骨架见 `doc/SmartCarOs-Appendix-A.md`。
- `pkg/drivers/mmu`：AArch64 4KB granule，1GB→2MB→4KB 逐级拆分。
- `pkg/drivers/smmu`：SMMUv3 StreamID→STE→CD→页表，命令/寄存器最小集合。
- `pkg/arch/cortex-m/`：Cortex-M 体系与 HAL（上下文/异常/NVIC/IPL/MPU/定时器/
  多核信号/SWFRT/TP），`ISA/{armv7-m,armv8-m,nxp-s32k1xx}` 与
  `soc/{s32k1xx,s32k3xx,s32gxx,hi7xxx,hc32f4xx}` 平台适配；
  详细说明见 `doc/porting-cortex-m.md`。

## 5. 构建与验证

- OS：ERIKA make（`mk/ee.mk`，`OSEE_OPT` + `OSEE_HAS_*` + `ee_oscfg.mk`）。
- LIB/BSW：CMake（顶层 `CMakeLists.txt`，通配收集模块）。
- 主机：`tests/host/test_*.c`，gcc 编译；本机 Device Guard 禁止执行未签名 exe，
  因此验收以编译通过为准，执行需在允许的运行环境。

## 6. 命名

- 产品：SmartCarOs（`SmartCarOs.h`、CMake project、文档）。
- OS：`osEE_`/`OsEE_`/`OSEE_`（AUTOSAR/ERIKA 约定）。
- BSW：AUTOSAR 模块前缀。
- 历史监控命名已清除；监控模块为 `Scm`。
- 许可证文本保留 ERIKA 版权（GPL 要求），产品衍生关系见 `NOTICE.md`。
