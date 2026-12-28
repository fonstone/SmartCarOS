# SmartCarOs 全功能验收矩阵

> 对照主提示词 §1 功能全集与 §4 Phase A–R 逐项登记。
> 状态含义：`已实现` = 代码完成且 gcc 编译通过；`已集成` = 与其他模块链路验证；
> `待补` = 明确缺口。

## A. LIB

| 项 | 文件 | 关键接口 | 状态 |
| --- | --- | --- | --- |
| 轻量 libc | `LIB/libc/qn_*.c` | `qn_memcpy/qn_memset/qn_str*/qn_rand` | 已实现 |
| ARM 汇编对齐 | `LIB/libc/arch/arm/qn_*.S` | `ldmia/stmia` 批量 | 已实现（仅 ARM32 构建启用） |
| BMC | `LIB/bmc/Bmc.c` + arch inline | Exchange/CAS/Fetch*/Flag*/Fence | 已实现 |
| MemMap | `LIB/MemMap/Lib_MemMap.h` | START/STOP 分节 + 配对校验 | 已实现 |

## B. 公共类型与配置

| 项 | 文件 | 状态 |
| --- | --- | --- |
| AUTOSAR 标准类型 | `BSW/Common/api/Std_Types.h`、`Platform_Types.h` | 已实现 |
| 编译器抽象 | `BSW/Common/api/Compiler.h`，OS 侧 `pkg/common/compilers/*` | 已实现 |
| BSW 全局配置 | `BSW/Common/api/Bsw_Config.h` | 已实现 |
| OS 配置收集 | `pkg/common/cfg/ee_cfg.h` + 生成 `ee_oscfg.h` | 沿用 |

## C–J. OS 内核

| Phase | 能力 | 文件 | 状态 |
| --- | --- | --- | --- |
| C | 任务/调度/上下文切换 | `ee_oo_scheduler.c`、`ee_oo_sched_*`、`ee_std_change_context.c` | 已实现（沿用） |
| C | oo 对象分层（附录 A） | `pkg/kernel/oo/ee_os_*`、`ee_kernel.h` CCB 扩展 | 已实现（15 对象 api/kernel/types） |
| C | std 对象获取/激活包装 | `pkg/std/kernel/ee_std_get_kernel_and_core.h`、`ee_std_activation_cb.*` | 已实现 |
| C | 栈初始化/监控 | `pkg/std/kernel/ee_std_init_stack.*`、`ee_std_stack_monitoring.*` | 已实现（任务/ISR/异常/系统栈哨兵、边界、峰值与使用率） |
| D | ISR1/ISR2/中断 API | `pkg/kernel/oo/ee_oo_api_osek.c`、arch 中断 | 已实现（沿用） |
| E | Resource/Event | `ee_oo_api_osek.c`、`ee_kernel_types.h` | 已实现（沿用） |
| E | Spinlock | `pkg/kernel/oo/ee_oo_spinlock.*` | 已实现（公开 API Get/Release/Try） |
| E | IOC | `pkg/kernel/oo/ee_oo_ioc.*` | 已实现（`OSEE_HAS_IOC`，含 IocSend/IocReceive） |
| F | Counter/Alarm | `ee_oo_counter.c`、`ee_oo_counter_api.c`、`ee_oo_alarm.c` | 已实现（含 Counter 公开 API） |
| F | Schedule Table | `pkg/kernel/oo/ee_oo_schedule_table.*` | 已实现（公开 API + Counter tick 驱动） |
| G | 多核 | `ee_oo_sched_global.c`、`ee_oo_multicore.*` | 已实现（StartCore/ShutdownAllCores） |
| G | 跨核 RPC/IPC | `pkg/kernel/oo/ee_oo_rpc.*` | 已实现（同步/异步队列 + 安全点分发） |
| H | OS-Application/ACL/保护钩子 | `ee_oo_protection.*`、`ee_std_mp.c` | 已实现（AppDB/AppCB 状态机、资源清理、ACL 位图、统一入口与策略） |
| H | 服务保护/Trusted Function | `ee_oo_protection.*` | 已实现（CheckObject* 服务 API、应用标识、终止/AllowAccess、可信函数上下文/优先级/跨核/嵌套） |
| H | 外设保护 | `ee_oo_protection.*` | 已实现（Read/Write/ModifyPeripheral8/16/32、范围与 ACL 校验、内核上下文直通） |
| H | MMU | `pkg/drivers/mmu/Mm_Mmu.*` | 已实现（1GB/2MB/4KB 自动粒度、块拆分、属性更新/解除、TLB、Query 与封装） |
| H | SMMU | `pkg/drivers/smmu/Mm_Smmu.*` | 已实现（StreamID→STE→CD→页表、原子配置写入、无效化、属性查询/解除） |
| H | MPU/PMP | `pkg/drivers/mpu`、`pmp`、`ee_std_mp.c` | 已实现（区域表/应用区域切换、PMSAv7 属性编码、PMP NAPOT/pmpcfg 与 HAL） |
| H | 栈监控 | `pkg/std/kernel/ee_std_stack_monitoring.*` | 已实现（哨兵+边界、轻量任务切换检查、全任务/ISR/异常/系统栈扫描、峰值字节/百分比与任务峰值更新） |
| I | StartOS/ShutdownOS | `ee_os_start_and_down_kernel.*`、`ee_oo_api_osek.c` | 已实现（五态/三屏障/模式/自动启动/关机/Idle/钩子） |
| J | 时序保护 TP | `pkg/kernel/oo/ee_oo_tp.*` | 已实现（任务执行/到达/锁定预算、ISR 预算、执行/锁定/到达峰值、临界区/资源/自旋锁埋点） |
| J | ARTI/ORTI | `pkg/kernel/oo/ee_oo_trace.*` | 已实现（256 槽事件环、溢出覆盖、任务/ISR/资源/错误埋点、ORTI 查询） |
| J | DFX | `ee_std_dfx.*`、`ee_cortex_m_dfx.c`、`Scm` | 已实现（寄存器/栈回溯/CRC32 快照/DLT/Dem/XCP/NvM） |
| arch | Cortex-M HAL | `pkg/arch/cortex-m/ee_cortex_m_*`、`ISA/*` | 已实现（源码+主机语法验证） |
| arch | SoC 平台 | `pkg/arch/cortex-m/soc/{s32k1xx,s32k3xx,s32gxx,hi7xxx,hc32f4xx}` | 已实现（LUT/门控/定时器/中断/多核） |

## K. BSW 服务层

| 模块 | 路径 | 关键接口 | 状态 |
| --- | --- | --- | --- |
| Common | `BSW/Common` | `Bsw_Crc*/Swap*/Clamp*/LinearInterpolate` | 已实现（错误码/位操作/CRC/端序/对齐/滤波插值） |
| Det | `BSW/Common` | `Det_ReportError/RegisterCallback/GetErrorCount` | 已实现（0/1 参数计数兼容、按模块计数、回调、DLT/DFX 钩子） |
| SchM | `BSW/Common` | `SchM_MainFunction`、互斥区 | 已实现 |
| EcuM | `BSW/services/EcuM` | `EcuM_Init_PreOS/StartOS/PostOS/GoSleep/Wakeup` | 已实现（8 态/分阶段/唤醒休眠/仲裁/关机） |
| BswM | `BSW/services/BswM` | `BswM_RuleTable/RequestMode/MainFunction` | 已实现（条件/动作规则、优先级、边沿 runOnce、多请求方及模式联动） |
| StbM | `BSW/services/StbM` | `StbM_GetTime/SetGlobalTime/GetTimeBaseState` | 已实现（时基状态机、同步/超时、偏移与速率偏差） |
| Tm | `BSW/services/Tm` | `Tm_Start/Stop/IsExpired/SetCallback` | 已实现（1us/10us/100us/1ms 预定义定时器、回调与 GPT 钩子） |
| IoHwAb | `BSW/services/IoHwAb` | `IoHwAb_DigitalRead/Write/Toggle` | 已实现（port/pinMask、方向与反转、模拟/PWM） |
| WdgM | `BSW/services/WdgM` | `WdgM_Alive/StartDeadline/StopDeadline/LogicalCheck` | 已实现（三类监督/故障动作/复位） |
| Dfs | `BSW/services/Dfs` | `Dfs_OpenFile/ReadFile/WriteFile/ListFiles` | 已实现（统一 I/O、DFX 计数、静态文件/权限/目录层） |

## L. BSW 通信栈

| 模块 | 路径 | 状态 |
| --- | --- | --- |
| PduR | `BSW/com/PduR` | 已实现（一源多目标、网关、上下行路由、TP 池、按源所有者 TX 确认、统计） |
| Com | `BSW/com/Com` | 已实现（大/小端位打包、更新位、组控制、元数据、Rx 回调） |
| ComM | `BSW/com/ComM` | 已实现（多请求方仲裁、PNC 通道映射、PNC/NM 联动） |
| IpduM | `BSW/com/IpduM` | 已实现（容器 + 子 PDU 复用/拆包） |
| ComXf | `BSW/com/ComXf` | 已实现（CRC 序列化、线性和枚举转换） |
| Can | `BSW/can/Can` | 已实现（含发送取消） |
| CanIf | `BSW/can/CanIf` | 已实现（含取消发送） |
| CanSM | `BSW/can/CanSM` | 已实现 |
| CanTp | `BSW/can/CanTp` | 已实现（SF/FF/CF/FC、BS/STmin、SN 与超时校验） |
| CanTrcv | `BSW/can/CanTrcv` | 已实现 |
| CanNm | `BSW/can/CanNm` | 已实现（通道映射/ComM-PDU 绑定、周期换算、Tx 确认统计、PN） |
| CanTSyn | `BSW/can/CanTSyn` | 已实现 |
| J1939Tp | `BSW/can/J1939Tp` | 已实现 |
| HsTp | `BSW/can/HsTp` | 已实现 |
| Lin / LinIf / LinSM / LinTp / LinTrcv / LinNm | `BSW/lin/*` | 已实现（LinIf 含调度表） |
| Eth / EthIf / EthSM / EthTSyn / EthFw | `BSW/eth/*` | 已实现（EthIf VLAN/优先级队列、链路状态、gPTP 角色、Pdelay/BMCA/漂移伺服） |
| TcpIp | `BSW/eth/TcpIp` | 已实现（ARP/IPv4/IPv6/ICMP/ICMPv6/NDP/UDP/TCP、多连接 accept、兼容回环） |
| SoAd | `BSW/eth/SoAd` | 已实现（PDU↔套接字映射、过滤、TCP 连接管理/自动重连） |
| SomeIp / SomeIpNm | `BSW/eth/SomeIp`、`BSW/nm/SomeIpNm` | 已实现（RPC、事件、SD、序列化、SOME/IP-TP 分片重组、服务级 NM） |
| DoIP | `BSW/eth/DoIP` | 已实现（UDP 发现/公告、路由激活、诊断透传、状态/电源/活动检测、TCP 流重组、TLS 握手/加密/HMAC 记录层） |
| Dds | `BSW/eth/Dds` | 已实现（主题/QoS/Writer/Reader、RTPS SPDP/SEDP/DATA/Heartbeat/AckNack、可靠重传、UDP 传输） |
| LdCom | `BSW/eth/LdCom` | 已实现 |

## M. 网络管理

| 模块 | 路径 | 状态 |
| --- | --- | --- |
| Nm | `BSW/nm/Nm` | 已实现（五态状态机、重复报文/超时、节点监控、PN 向量） |
| CanNm | `BSW/can/CanNm` | 已实现（8 字节标准 PDU、重复报文、节点 ReadySleep 快速休眠、PN） |
| UdpNm | `BSW/nm/UdpNm` | 已实现（10 字节标准 PDU、PNC 过滤/超时、ComM PNC、SOME/IP-SD 联动） |
| LinNm | `BSW/lin/LinNm` | 已实现（主/从角色、控制字节、被动唤醒与 ComM 通知） |
| J1939Nm | `BSW/nm/J1939Nm` | 已实现（NAME 仲裁/地址声明、Cannot Claim 换址、命令休眠、节点监控、标准 29-bit/64-bit 线格式可选） |
| J1939Rm | `BSW/nm/J1939Rm` | 已实现（优先级调度、带宽预算、取消、抢占统计） |
| OsekNM | `BSW/nm/OsekNM` | 已实现（直接/环模式、令牌传递与丢失恢复、通道映射、周期换算、统计） |
| Pnc | `BSW/nm/Pnc` | 已实现（三态状态机、PN 向量计算/解析、跨通道网关映射） |

## N. 诊断栈

| 模块 | 路径 | 状态 |
| --- | --- | --- |
| Dcm | `BSW/diag/Dcm` | 已实现（DSL/DSD/DSP、P2/P2*/S3、三级安全访问+失败延时/锁定、共享 VIN、TX 确认、DoIP 响应路由） |
| Dem | `BSW/diag/Dem` | 已实现（双向去抖、老化/CycleEnd、冻结帧/扩展数据、代次校验 NvM 原子恢复、FiM 联动、DET 细分） |
| FiM | `BSW/diag/FiM` | 已实现（Dem 事件联动、手动覆盖、抑制计数） |
| Dlt | `BSW/diag/Dlt` | 已实现（级别过滤、文本/数值/二进制日志、宽度/精度/长度格式化、标准 DLT 头、环形缓冲、统计、Det 联动） |
| J1939Dcm | `BSW/diag/J1939Dcm` | 已实现（DM1/DM2 多帧、DM3/DM11 策略、DM12 单帧兼容与完整设备标识多帧、周期广播） |

## O. 存储栈

| 模块 | 路径 | 状态 |
| --- | --- | --- |
| NvM | `BSW/nvm/NvM` | 已实现（块描述符/队列/CRC/冗余、顺序块集提交、多块数据集/代次头、缓存读、运行统计与状态查询） |
| MemIf | `BSW/nvm/MemIf` | 已实现（Fee/Ea 路由） |
| Fee | `BSW/nvm/Fee` | 已实现（双 bank 磨损均衡/GC、健康与磨损统计、容量查询、可配置块长/bank） |
| Ea | `BSW/nvm/Ea` | 已实现（实例轮转、CRC、健康/轮转统计、容量查询、可配置块长/实例数） |
| Vbl | `BSW/nvm/Vbl` | 已实现（A/B 双区、CRC/签名校验、防回滚版本、断点续传位图、回退、弱 HAL） |
| Fls | `BSW/nvm/Fls` | 已实现（双扇区模拟、HAL 钩子与介质信息/ECC 统计、访问统计） |
| Eep | `BSW/nvm/Eep` | 已实现（EEPROM 模拟、HAL 钩子/介质信息/ECC 统计、访问统计） |

## P. 安全与加密栈

| 模块 | 路径 | 状态 |
| --- | --- | --- |
| Crypto | `BSW/crypto/Crypto` | 已实现（AES-128 CTR/ECB/CBC、CMAC、HMAC-SHA256、SHA-256、CRC32、静态随机数、原始块/CMAC 接口） |
| KeyM | `BSW/crypto/KeyM` | 已实现（加密 NV 两代原子更新、访问掩码/一次性写入、Load/Unload/Replace/Derive/Erase、统计与 HAL 钩子） |
| CryIf | `BSW/crypto/CryIf` | 已实现（多驱动函数表/注册、KeyMap 路由、算法分派、同步/异步 Job 队列与 MainFunction） |
| Csm | `BSW/crypto/Csm` | 已实现（Service 配置表与权限、SecOC/E2E/OTA/DIAG 服务、MAC 截断、CRC32、Job 队列兼容） |
| Fvm | `BSW/crypto/Fvm` | 已实现（可配置长度/阈值/持久化步长、GetAndIncrement、滑动窗口/gap 抗重放、溢出触发密钥更新、NvM 基准恢复与统计） |
| SecOC | `BSW/crypto/SecOC` | 已实现（可配置 1/2/4 字节新鲜度与 4/8/16 字节 MAC、偏移/最大差值、发送/接收保护、事件与统计） |
| IdsM | `BSW/crypto/IdsM` | 已实现（事件参数/聚合、速率/非法 ID/总线静默/诊断规则监控、Dem/Dlt/FiM 联动、功能抑制配置） |
| E2E | `BSW/crypto/E2E` | 已实现（Profile 01/02/03/05、CRC8/CRC16/CRC32/CMAC16、配置表、状态化计数器与丢失状态机） |

## Q. 标定与监控

| 模块 | 路径 | 状态 |
| --- | --- | --- |
| Xcp | `BSW/cal/Xcp` | 已实现（CAN/Eth 双传输、会话/资源/诊断互斥、种子密钥、标定页/MTA、周期/事件 DAQ/时间戳、PGM A/B 双区/CRC32 校验、只读指标映射与统计） |
| Scm | `BSW/cal/Scm` | 已实现（CPU/任务/ISR/栈/调度指标、内核钩子、Dlt/Dem 阈值告警、NvM 峰值/故障/DFX 持久化、XCP 指标与 DFX 只读区、OS 保护错误上报联动） |

## R. 集成验收

| 项 | 证据 | 状态 |
| --- | --- | --- |
| LIB 编译 | gcc `-Wall -Wextra` 通过 | 已验证 |
| BSW 全量语法 | `tools/check_syntax.ps1` | 已验证（84 LIB/BSW + 17 OS 内核文件 0 失败） |
| 主机测试 | `tests/host/test_*.c`（13 个文件，含 test_main） | WSL Linux gcc 运行 113 项全通过（ASan/UBSan 通过） |
| 编码规范 | UTF-8/LF/4 空格/分节/命名 | 已验证（444 文件 0 违规） |
| Cortex-M 语法 | `tools/check_cortex_m_syntax.ps1`（核心+ISA+5 SoC+扩展内核） | 已验证（119 文件 0 失败） |
| 网络管理验收 | 统一五态状态机、PN/PNC 与网关桥接、J1939 仲裁、OSEK 直接/环模式 | 已验证（`test_nm_stack.c` 9 项用例全通过） |
| 诊断栈验收 | Dcm 定时/安全/服务、Dem 去抖/老化/冻结帧/NvM、FiM/Dlt/Det、J1939Dcm、DoIP 端到端 | 已验证（`test_diag_stack.c` 5 项用例全通过） |
| 安全加密栈验收 | 标准向量/密钥生命周期/驱动路由异步/服务/持久化/SecOC/IdsM/E2E 状态机 | 已验证（`test_crypto_stack.c` 8 项全通过） |
| 标定与监控栈验收 | 会话安全/资源互斥/标定页/传输切换、DAQ 周期与事件/时间戳、PGM A/B 双区/CRC32、Scm 指标/告警/持久化/XCP 映射 | 已验证（`test_cal_stack.c` 4 项全通过） |
| OS 启动与关机验收 | I1 五态与数据初始化/I2 三屏障自动启动钩子/I3 分级关机与多核关机/I4 ControlIdle 模式解析 | 已验证（`test_os_startup.c` 8 项全通过；多核专项自测通过） |
| OS 扩展与 DFX 验收 | TP/ARTI/ORTI/DFX/栈监控/钩子 J1–J4 | 已验证（`test_os_extensions.c` 13 项 + `test_bsw_dfx.c` 1 项） |
| OS 内存保护验收 | H1–H5 应用/ACL/可信函数/MMU/SMMU/MPU/PMP/外设/栈监控 | 已验证（`test_os_memory_protection.c` 9 项；主机 122 项全通过） |
| BSW 服务层验收 | K1 EcuM 状态/时序、K2 BswM 仲裁、K3 StbM/Tm/IoHwAb、K4 WdgM/Common/Dfs/Det | 已验证（`test_bsw_services.c` 9 项全通过） |
| 命名清理 | 历史监控命名零残留 | 已验证（全仓 0 命中） |


## 多核补充状态

| 项 | 文件 | 状态 |
| --- | --- | --- |
| 多核控制块与启动/关机 | `ee_kernel_types.h`、`ee_oo_multicore.*` | 已完成（KCB/KDB/CCB、三屏障、关机） |
| 跨核 RPC 与异步动作 | `ee_oo_rpc.*`、`ee_oo_api_osek.*` | 已完成（白名单、队列锁、异步动作） |
| 核间 HAL | `ee_std_change_context.c`、`ee_aarch64_int.c` | 已完成（递归自旋锁、SGI/IPI） |

`tests/mc/test_os_multicore.c` 在三核配置下覆盖 KCB/KDB/CCB 绑定、核心启动错误码、
RPC 白名单与队列满、跨核激活/事件/任务状态、异步动作、屏障复用、自旋锁重入、
StartOS 主流程与 ShutdownAllCores，共 7 项通过。
