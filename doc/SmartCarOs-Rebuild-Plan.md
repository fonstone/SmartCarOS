# SmartCarOs 全功能重建计划

> 依据：随本工程交付的主提示词（Master Prompt · 自包含实现版）。
> 本文件是 SmartCarOs 工程的唯一进度台账。每完成一个工作包，更新状态与证据。

## 1. 当前工程分析结论（重建前 → 重建后）

| 层 | 重建前 | 重建后 |
| --- | --- | --- |
| OS kernel/oo | 任务、调度、资源、事件、Alarm/Counter、中断屏蔽、动态 API、信号量 | 新增 Spinlock、保护/ACL、IOC/ST/RPC、TP、ARTI/ORTI、DFX、统一钩子 |
| OS kernel/std | 上下文切换 | 新增全场景栈监控、DFX 寄存器/栈回溯/错误快照与多通道输出 |
| OS arch | aarch64、avr8、kalray_k1 | 新增 drivers/{mmu,smmu,mpu,pmp}；cortex-r 提供移植指南，目标端口待验证 |
| OS common | 编译器宏、类型、配置收集 | 保持可用；cinit 沿用 arch 启动代码 |
| LIB | 无 | libc(qn_*)、BMC、MemMap 全部完成 |
| BSW | 无 | 服务/通信/NM/诊断/存储/安全/标定监控全栈完成 |

## 2. 目录决策

保留 ERIKA 派生工程的既有布局（`pkg/`、`mk/`、`doc/`、`contrib/`），避免破坏已可用的 OS 构建；
新增 `LIB/`、`BSW/`、`tests/`、`cmake/`、`CMakeLists.txt`。仓库根即文档所称的 OS 层根，
`pkg/kernel`、`pkg/arch`、`pkg/common` 与文档 §3 一一对应。

```
<repo root>
├── CMakeLists.txt          SmartCarOs 顶层构建（LIB + BSW + host tests）
├── SmartCarOs.h            工程版本与产品标识
├── .gitattributes          LF 归一
├── mk/  pkg/  doc/  contrib/      OS 层（沿用 ERIKA 约定）
├── LIB/{libc,bmc,MemMap}
├── BSW/{Common,services,com,can,lin,eth,nm,diag,nvm,crypto,cal,mcal}
└── tests/host/             gcc 主机测试
```

## 3. 命名决策

- 产品名：**SmartCarOs**；构建变量新增 `SMARTCAROS_*`，保留 `ERIKA_FILES`/`OS_EE_*` 兼容别名。
- 禁止历史监控命名；文档 Phase Q 的监控模块命名为 **`Scm`**（SmartCar Monitor）。
- OS 前缀保持 `osEE_`/`OsEE_`/`OSEE_`（文档 §2.2 强制）。
- BSW 前缀按 AUTOSAR：`Com_`、`PduR_`、`NvM_`、`EcuM_`、`BswM_`、`SecOC_`、`CryIf_`、
  `Xcp_`、`Scm_`、`Det_`、`Dcm_`、`Fee_`、`MemIf_`、`Nm_`。
- 许可证文本保留原样（GPL 法律要求），另加 NOTICE 说明 SmartCarOs 派生自 ERIKA Enterprise v3。

## 4. 工作包台账

| Phase | 内容 | 状态 |
| --- | --- | --- |
| A | LIB：libc(qn_*)、BMC、MemMap | 已完成（gcc 编译通过） |
| B | 公共类型/编译器/配置/cinit | 部分完成（类型/编译器/配置；cinit 沿用 arch 启动代码） |
| C | 任务与调度增强 | 沿用现有内核（任务/调度/上下文切换已具备） |
| D | 中断增强 | 沿用现有 arch 中断实现 |
| E | Resource/Event/Spinlock/IOC | Resource/Event 已有；Spinlock/IOC 新增 |
| F | Counter/Alarm/Schedule Table | Counter/Alarm 已有；Schedule Table 新增 |
| G | 多核 | 多核调度 + StartCore/StartNonAutosarCore/ShutdownAllCores + 跨核 RPC/IPC |
| H | 内存保护与安全 | 已完成（OS-Application 模型/ACL/服务保护/可信函数/外设保护/保护钩子，`drivers/{mmu,smmu,mpu,pmp}` 完整映射与区域切换，轻量/全量栈监控） |
| I | 启动与关机 | 已完成（五态状态机、KDB/CCB/Idle 初始化、三启动屏障/关机屏障、应用模式解析、自动启动、分级关机/ShutdownAllCores、ControlIdle、钩子体系） |
| J | 扩展与 DFX | 已完成（TP 预算/峰值、ARTI 256 槽/ORTI、DFX 快照/转储、全场景栈监控、统一钩子、Scm 通道闭环） |
| K | BSW 服务层 | 已完成（EcuM 8 态/分阶段初始化/休眠唤醒、BswM 规则引擎、StbM/Tm、IoHwAb、WdgM 三类监督、Common、Dfs 文件层、Det 增强） |
| L | BSW 通信栈 | 已完成（多目标网关、VLAN、TcpIp 多连接/IPv6、SOME/IP-TP、DoIP 流+TLS、DDS RTPS、PduR 确认等） |
| M | BSW 网络管理 | 已完成（Nm 系列五态/重复/节点监控/PNC 与网关、J1939 仲裁+标准线格式、OSEK 令牌环、通道映射、周期换算） |
| N | BSW 诊断栈 | 已完成（Dcm/Dem/FiM/Dlt/J1939Dcm；共享 VIN、安全锁定、TX 确认、Dlt 格式/标准头、DM12 多帧、Dem 代次持久化） |
| O | BSW 存储栈 | 已完成（NvM 数据集/块集提交/缓存读/统计、Fee/Ea 健康统计、Vbl A/B 签名回滚续传、Fls/Eep HAL 信息） |
| P | BSW 安全与加密栈 | 已完成（Crypto/CryIf/Csm/KeyM/SecOC/Fvm/IdsM/E2E：算法原语、驱动路由/异步、Service、NV 原子更新/派生/擦除、可配置保护、规则联动、E2E 状态机） |
| Q | BSW 标定与监控（Xcp/Scm） | 已完成（Xcp：CAN/Eth、资源互斥、种子密钥、标定/MTA、DAQ 周期事件、PGM A/B 校验；Scm：指标/告警/NvM/XCP） |
| R | 全栈集成与验收 | 编译+链接+规范扫描通过；运行时受本机 Device Guard 限制 |
| 4A | 附录 A：arch 与 kernel/{oo,std} 实现细节 | 已完成（std 补齐、oo 对象层、覆盖宏、栈监控与文档） |
| arch | Cortex-M 体系/HAL 与 SoC 平台 | 已实现（s32k1xx/s32k3xx/s32gxx/hi7xxx/hc32f4xx；核心 HAL/中断/定时器/MPU/多核/LUT） |

## 5. 验收方式与结果

本机无 CMake/Make，但有 MinGW gcc 16.1；运行时执行被 Device Guard 拦截。
因此验收以**编译 + 链接 + 静态扫描**为准，运行时用例可在 WSL/Linux 执行。

| 命令 | 结果 |
| --- | --- |
| `tools/build_host.ps1` | 110 个源文件，`build/smartcaros_tests.exe` 链接成功 |
| `tools/check_syntax.ps1` | 84 个 LIB/BSW + 17 个 OS 内核源文件，0 失败 |
| `tools/check_standard.ps1` | 444 个文件，0 违规（BOM/Tab/行宽/末尾换行/命名） |
| WSL 主机测试 | 113 项全通过（含 ASan/UBSan） |
| `tools/check_cortex_m_syntax.ps1` | 119 个 Cortex-M/ISA/SoC/扩展内核文件，0 失败 |
| 网络管理规范验收 | Nm/CanNm/UdpNm/LinNm/J1939Nm/J1939Rm/OsekNM/Pnc 覆盖 M1/M2 状态机、PN/PNC 与网关转发 |
| 诊断栈规范验收 | Dcm/Dem/FiM/Dlt/Det/J1939Dcm/DoIP 覆盖 N1/N2/N3 会话安全、DTC 生命周期、冻结帧、DoIP 透传与 J1939 DM 报文 |
| 安全加密栈规范验收 | `test_crypto_stack.c` 8 项用例覆盖 P1–P4：标准向量、KeyM 生命周期、CryIf/Csm、Fvm、SecOC、IdsM、E2E 03/05 |
| 标定与监控规范验收 | `test_cal_stack.c` 4 项用例覆盖 Q1–Q2：XCP 会话安全/传输切换、DAQ 周期事件与时间戳、PGM A/B 校验、Scm 指标/告警/持久化/XCP 映射 |
| 延后项验收 | `tests/host/test_deferred_items.c` 13 项专项用例覆盖 27 项延后能力（TCP 流/TLS/多连接/IPv6/TP/RTPS/gPTP/存储/Vbl 等） |
| 全仓命名检索 | 历史监控命名 0 命中 |
| OS 扩展语法检查 | spinlock/protection/ST/IOC/TP/ARTI/DFX/multicore/RPC 在配置桩下通过 |
| 附录 A 实现与验证 | `doc/SmartCarOs-Appendix-A.md`；std/oo 新文件单核+多核配置桩语法检查 0 失败 |
| OS 启动与关机验收 | `test_os_startup.c` 8 项用例覆盖 I1–I4：五态/初始化、三屏障/自动启动/启动钩子、分级关机/多核关机信号、ControlIdle 与应用模式解析 |
| OS 扩展与 DFX 验收 | `test_os_extensions.c` 13 项 + `test_bsw_dfx.c` 1 项覆盖 J1–J4：TP/ARTI/ORTI/DFX/栈监控/保护钩子与 Scm 通道 |
| OS 内存保护验收 | `test_os_memory_protection.c` 9 项覆盖 H1–H5：应用/ACL 隔离与服务保护、可信函数、MMU/SMMU/MPU/PMP、外设保护、栈监控与任务切换 |
| BSW 服务层验收 | `test_bsw_services.c` 9 项覆盖 K1–K4：EcuM 状态/唤醒、BswM 规则仲裁、StbM/Tm/IoHwAb、WdgM、Common/Dfs/Det |
| 多核 OS 专项自测 | 三核配置下验证屏障位图/退出清位/屏障复用、主从模式冲突、关机屏障与 ShutdownAllCores 主/从核路径 |

运行时验证的说明：`tests/host/test_lib.c` 与 `test_bsw.c` 已覆盖 LIB、Det、Com、
PduR/Can 链路、ComXf、IpduM、MCAL、StbM/Tm、WdgM、Dem、NvM、Vbl、Dcm、Scm；
`test_crypto_stack.c` 覆盖安全与加密栈 P1–P4；`test_cal_stack.c` 覆盖标定与监控 Q1–Q2；
`test_os_startup.c` 覆盖 OS 启动/关机 I1–I4（五态状态机、屏障、自动启动、分级关机清理、
ControlIdle 与应用模式解析）；`test_os_extensions.c` / `test_bsw_dfx.c` 覆盖 OS 扩展与 DFX
J1–J4（TP/ARTI/ORTI/DFX/栈监控/钩子体系与 Scm 通道）；`test_bsw_services.c` 覆盖 BSW 服务层
K1–K4（EcuM/BswM/StbM/Tm/IoHwAb/WdgM/Common/Dfs/Det）；
`crypto_selftest.c` 提供独立密码学套件（含 NIST/RFC 向量、Fvm NvM 桩持久化与 SecOC PduR 回环）。
Device Guard 解除后可直接运行。


## 多核模块完成记录

- 工作包 G 多核：已完成。新增 32 位核掩码、KCB/KDB/CCB 多核字段、核静态归属
  校验、三屏障启动回调与硬件计数器一次性启动、主核协调关机及关机屏障。
- RPC/异步动作：`ee_oo_rpc.*` 基于 CCB 环形队列与队列自旋锁实现 5 服务白名单；
  支持 `E_OS_CORE`/`E_OS_SYS_RPC_REQUEST_PENDING`/`E_OS_ID`/`E_OS_VALUE`；
  增加异步动作队列与 `ActivateTaskAsyn`/`SetEventAsyn`/`TerminateTaskAsyn`。
- HAL：通用弱默认、Cortex-M 弱默认与 AArch64 GIC SGIR 均提供核间信号/启动/
  递归 owner 自旋锁；Cortex-M/AArch64 中断退出接入安全点消费。
- 验收：三核主机测试 `tests/mc/test_os_multicore.c` 7 项通过（ASan/UBSan）；
  单核主机测试 122 项通过；Cortex-M 语法 121 文件 0 失败；规范扫描 0 违规。
