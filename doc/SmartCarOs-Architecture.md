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
       → NvM 峰值/故障/DFX 状态保存；Scm_BindXcp/Scm_BindDfxXcp 注册只读指标区
OS 扩展：TP 预算/峰值 → ProtectionHook/ARI/DFX 快照 → Scm_ReportProtectionError
       ↳ DLT 日志 / Dem 保护故障 / XCP 只读状态；ARTI 256 槽事件环供离线回放
```

### 2.7 BSW 服务层

```
初始化：EcuM_Init_PreOS（存储/MCAL/早期看门狗）→ EcuM_StartOS → EcuM_Init_PostOS
       → 通信栈 → BswM → 诊断/故障 → 安全/加密 → 标定/监控（Xcp/Scm）
模式：BswM 条件/动作规则表按优先级仲裁，runOnce 边沿触发，联动 ComM/EcuM/Dcm
时间：StbM（同步/本地/超时状态）↔ CanTSyn/EthTSyn；Tm 预定义 1us/10us/100us/1ms
服务：IoHwAb（方向/反转/Toggle）、WdgM（Alive/Deadline/Logical）、Dfs 静态文件层
      与 Det 统一错误收口（按模块计数/回调/DLT/DFX 钩子）
休眠：RUN → POST_RUN → NvM 保存 → PREPARE_SLEEP → SLEEP；唤醒源记录后重新走启动
```

## 3. BSW 模块约定

- 每模块 `api/<Mod>.h` + `src/<Mod>.c`，配置常量集中在 `Bsw_Config.h` 或模块内部静态表。
- 公开 API 返回 `Std_ReturnType`；参数错误经 `Det_ReportError`。
- 所有模块可独立编译，主机 gcc 验证；无动态内存、无 OS 头依赖。
- 与 OS 的边界：`SchM` 提供主函数调度与互斥区；`Scm` 通过弱 HAL 钩子读取 OS 指标，
  `Scm_ReportProtectionError/ReportDfxEvent/StoreDfxSnapshot` 接收 OS 扩展与 DFX 事件并联动
  DLT/Dem/XCP/NvM，OS 侧仅通过 `OSEE_HAS_BSW_HOOKS` 弱集成桥调用，不引入 BSW 头依赖。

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
- `pkg/std/kernel/ee_std_stack_monitoring.*`：0xA5 哨兵、指针边界与溢出检测、任务切换轻量检查
  `osEE_stack_monitoring_light`、全任务/ISR/异常/系统栈扫描 `osEE_stack_monitoring_all`、
  任务峰值更新与百分比查询（`osEE_stack_get_peak_percent`）。
- `pkg/kernel/oo/ee_oo_tp.*`：任务执行/到达/锁定预算与峰值、ISR 执行预算、锁嵌套计数、
  报告去重；挂接任务切换、关中断/资源/自旋锁与 Cortex-M ISR 分发。
- `pkg/kernel/oo/ee_oo_trace.*`：ARTI 256 槽环形事件缓冲（原子写入、溢出丢弃最旧）、
  任务/ISR/资源/保护错误埋点与 ORTI 查询接口。
- `pkg/std/kernel/ee_std_dfx.*`：统一 `Dfx_RegDumpType`、帧指针栈回溯、`Dfx_ErrorSnapshotType`
  （魔数 `DFX0` + CRC32）、性能计数器与 DLT/XCP/NvM/Bridge 弱钩子；Cortex-M 强实现位于
  `pkg/arch/cortex-m/ee_cortex_m_dfx.c`。
- `pkg/kernel/oo/ee_oo_protection.*`：OS-Application 静态描述符/运行控制块与状态机
  （终止清理任务/ISR2/Alarm/调度表/计数器和重启任务）、ACL 对象位图与
  CheckObjectAccess/CheckObjectOwnership/CheckTaskMemoryAccess/CheckISRMemoryAccess、
  Trusted Function（目标应用上下文切换、优先级上限、嵌套计数、跨核拒绝）、
  Read/Write/ModifyPeripheral8/16/32 范围与权限校验、统一多参数保护入口（兼容历史单参数调用宏）、
  重入关机、ProtectionHook 策略分发、ApplicationHook/UserHook 注册与 ErrorHook 联动。
- `pkg/std/kernel/ee_std_mp.c`：任务切换应用上下文切换、按应用配置 MPU/PMP 区域，
  以及 `osEE_mmu_*`/`osEE_smmu_*` 驱动封装。
- `pkg/std/ee_std.h`：std 收集头，`kernel/oo` 经 `ee_kernel.h` 使用。
- `pkg/kernel/oo/ee_os_<obj>_{types_api,types_kernel,api,kernel}.*`：
  对象分层（task/scheduler/irq/resource/spinlock/event/counter/alarm/st/
  mc/ioc/access_and_owner/protection_hook/osa/start_and_down），
  统一 `OSEE_WRAP` → `osEE_<Obj>_implement` → `osEE_oo_<Obj>` 调用链。
- 详细实现与代码骨架见 `doc/SmartCarOs-Appendix-A.md`。
- `pkg/drivers/mmu`：AArch64 4KB granule，1GB/2MB/4KB 自动粒度映射、块拆分、
  属性更新/解除映射、TLB 维护与 `Mm_MmuQuery`。
- `pkg/drivers/smmu`：SMMUv3 StreamID→STE→CD→页表，静态对齐池、两步配置与无效化、
  属性查询与解除映射。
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


### 4.1 多核 OS 实现要点（补充）

- 类型与共享状态：`CoreMaskType` 为 `uint32_t`；`OS_CORE_MAX_NUM` 默认按最大
  `OSEE_USED_CORES` 与 4 配置。KCB 保存全局核掩码/关机标志，KDB 保存
  `core_num`、`p_ccb_table[]` 与三启动屏障/关机屏障，CCB 保存每核 `core_lock`、
  `action_async_queue`、`rpc_queue`、`core_id` 与 `is_autosar_core`。
- 启动：`osEE_kernel_data_init_core` 按核初始化 CCB/Idle/TCB；`StartOS` 全部核
  经三屏障同步，主核完成全局初始化后从核进入 STARTED，屏障 3 回调一次性启动
  硬件计数器。
- 跨核服务：`ActivateTask`/`SetEvent` 远端调用返回 pending 并入队目标核 RPC；
  目标核在调度点、计数器 tick、ISR 退出与 Idle 调用 `osEE_do_action_async` 消费
  RPC 与异步动作队列；白名单外服务拒绝并返回错误码。
- 同步与原语：`osEE_hal_spin_lock` 采用 owner+递归深度编码，同核重入不丢锁；
  `osEE_hal_spin_get_owner` 返回 `CoreIdType`；AArch64 使用 GICv2 SGIR 发送 SGI，
  Cortex-M 使用 SoC MSCM/IIRQ 路由。
- 关机：`ShutdownAllCores` 仅主核受理，设置全局关机标志与错误，向已启动其他
  AUTOSAR 核发送关机信号，各核进入 `ShutdownOS` 屏障汇合后停机。
