# SmartCarOs

SmartCarOs 是面向车载嵌入式控制器的 AUTOSAR 兼容实时平台：以 ERIKA Enterprise v3
的 OS 内核为基础，向上补全 **LIB**、**BSW 全栈**、**多核/内存保护/DFX** 能力，
形成可裁剪、可移植、可观测的一体化工程。

> 历史说明：OS 内核源自 ERIKA Enterprise v3（GPL v2 + linking exception），
> 许可证与版权声明保持不变，详见 `LICENSE.TXT`、`THIRDPARTY.TXT` 与 `NOTICE.md`。
> 历史命名已全部清除；监控模块命名为 **Scm**（SmartCar Monitor）。

## 1. 组成

```
SmartCarOs
├── SmartCarOs.h             产品标识与版本
├── pkg/kernel/oo            AUTOSAR OS 对象层（任务/调度/资源/事件/时间/自旋锁）
├── pkg/std/kernel           上下文切换、栈监控等可移植支撑
├── pkg/arch                 aarch64、avr8、kalray_k1、cortex-m（含 5 个 SoC）
├── pkg/common               编译器抽象、公共类型、配置收集
├── pkg/drivers/mmu          AArch64 MMU（4KB granule，三级页表）
├── pkg/drivers/smmu         SMMUv3（StreamID → STE → CD → 页表）
├── mk/                      ERIKA make 规则（OS 构建）
├── LIB/libc                 qn_* 轻量 libc
├── LIB/bmc                  原子原语（ARM/AArch64/PowerPC/TriCore/通用）
├── LIB/MemMap               分节宏
├── BSW/Common               标准类型、编译器抽象、Det、SchM、全局配置
├── BSW/services             EcuM/BswM/StbM/Tm/IoHwAb/WdgM/Dfs
├── BSW/com                  PduR/Com/ComM/IpduM/ComXf
├── BSW/can                  Can/CanIf/CanSM/CanTp/CanTrcv/CanNm/CanTSyn/J1939Tp/HsTp
├── BSW/lin                  Lin/LinIf/LinSM/LinTp/LinTrcv/LinNm
├── BSW/eth                  Eth/EthIf/EthSM/EthTSyn/EthFw/TcpIp/SoAd/SomeIp/LdCom/Dds/DoIP
├── BSW/nm                   Nm/UdpNm/J1939Nm/J1939Rm/OsekNM/SomeIpNm/Pnc
├── BSW/diag                 Dcm/Dem/FiM/Dlt/J1939Dcm
├── BSW/nvm                  NvM/MemIf/Fee/Ea/Vbl/Fls/Eep
├── BSW/crypto               CryIf/Csm/KeyM/SecOC/Fvm/IdsM/E2E/Crypto
├── BSW/cal                  Xcp/Scm
├── BSW/mcal                 Dio/Adc/Spi/Gpt
├── tests/host               主机单元测试
└── doc                     架构、重建计划、附录 A 实现细节与验收记录
```

## 2. 构建

### 2.1 LIB + BSW + 主机测试（CMake）

```sh
cmake -S . -B build -DSMARTCAROS_BUILD_TESTS=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

### 2.2 仅主机 gcc（无 CMake 环境）

```sh
gcc -std=c99 -I LIB/libc -I LIB/bmc -c LIB/libc/*.c LIB/bmc/Bmc.c
gcc -std=c99 -I BSW/Common/api -I LIB/MemMap -I LIB/libc -I LIB/bmc \
    $(find BSW -path '*/src/*.c') tests/host/test_*.c -o smartcaros_tests
./smartcaros_tests
```

### 2.3 OS 内核（ERIKA make）

OS 仍使用 `mk/ee.mk` + `OSEE_OPT` + `OSEE_HAS_*` + `ee_oscfg.mk` 构建；
目标架构、编译器与 SoC 由 `pkg/arch/<arch>/ee_pull.mk` 选择。

## 3. 裁剪

所有可选对象使用 `OSEE_HAS_*` 门控；BSW 能力开关集中在
`BSW/Common/api/Bsw_Config.h`（`BSW_CFG_*`）。模块之间无动态内存依赖，
缓冲与对象均为静态分配。

## 4. 编码规范

统一遵守：

- UTF-8 无 BOM、LF 行尾、4 空格、行宽 ≤ 120、文件末尾单换行。
- OS 前缀 `osEE_`/`OsEE_`/`OSEE_`；BSW 前缀 `Com_`/`PduR_`/`NvM_`/`EcuM_`/…。
- 分节：`LIB_START_SEC_CODE`/`LIB_STOP_SEC_CODE` + `Lib_MemMap.h`。
- 参数错误统一 `Det_ReportError`；BSW 公开 API 返回 `Std_ReturnType`。

详细规则见 `doc/SmartCarOs-Rebuild-Plan.md` 与主提示词编码规范章节。

## 5. 验收状态

| 项 | 结果 |
| --- | --- |
| LIB 主机编译 | `gcc -std=c99 -Wall -Wextra` 通过 |
| BSW 全量编译+链接 | 110 个源文件，`build/smartcaros_tests.exe` 链接成功 |
| 语法扫描 | `tools/check_syntax.ps1`：84 个 LIB/BSW + 17 个 OS 内核文件，0 失败 |
| 编码规范扫描 | `tools/check_standard.ps1`：444 文件，0 违规 |
| Cortex-M 语法 | `tools/check_cortex_m_syntax.ps1`：119 文件，0 失败 |
| 命名清理 | 全仓无历史监控命名 |
| 运行时测试 | WSL Ubuntu gcc：`smartcaros_tests` 122 项全通过（含 ASan/UBSan） |
| OS 扩展与 DFX | TP/ARTI/DFX/栈监控/保护钩子与 Scm 通道；`test_os_extensions.c` 13 项 + `test_bsw_dfx.c` 1 项通过 |
| OS 内存保护与安全 | App/ACL/可信函数/外设/栈监控/MMU/SMMU/MPU/PMP；`test_os_memory_protection.c` 9 项 H1–H5 通过 |
| BSW 服务层补全 | EcuM 8 态/分阶段/休眠唤醒、BswM 规则引擎、StbM/Tm/IoHwAb、WdgM 三类监督、Common/Dfs/Det；`test_bsw_services.c` 9 项通过 |
| OS 启动与关机 | 五态状态机、KDB/CCB/Idle 数据初始化、多核三屏障、应用模式解析、StartOS 自动启动、分级关机/ControlIdle（`test_os_startup.c` 8 项通过） |
| 通信栈补全 | PduR/Com/ComM/IpduM/ComXf/Eth 栈/TcpIp/SoAd/SomeIp/SomeIpNm/DoIP/DDS/CanTp |
| 网络管理补全 | 通用 Nm/CanNm/UdpNm/LinNm/J1939Nm/J1939Rm/OsekNM/Pnc（PN 向量、PNC 三态与网关映射、J1939 地址仲裁、OSEK 令牌环） |
| 诊断栈补全 | Dcm UDS 服务/定时/安全、Dem 去抖/老化/冻结帧/NvM、FiM/Dlt/Det、J1939Dcm、DoIP 端到端 |
| 安全加密栈补全 | Crypto/CryIf/Csm/KeyM：AES-CTR/ECB/CBC/CMAC/HMAC-SHA256/SHA-256/CRC32/随机数、多驱动异步、Service 配置、NV 原子更新/派生/擦除 |
| 安全加密栈补全（续） | SecOC/Fvm/IdsM/E2E：可配置新鲜度/MAC、滑动窗口/溢出触发、规则监控与 Dem/Dlt/FiM 联动、E2E 01/02/03/05 状态机 |
| 标定与监控补全 | Xcp：CAN/Eth 传输、会话/资源/诊断互斥、种子密钥、标定页/MTA、周期/事件 DAQ/时间戳、PGM A/B 双区/CRC32 校验 |
| 标定与监控补全（续） | Scm：CPU/任务/ISR/栈/调度指标、Dlt/Dem 阈值告警、NvM 峰值/故障持久化、XCP 只读指标区映射 |
| 延后项通信 | 多连接 TcpIp/IPv6、DoIP TLS+TCP 流、SOME/IP TP、DDS RTPS、EthTSyn gPTP、PduR 所有者确认 |
| 延后项 NM | 周期换算、通道映射、J1939 标准线格式、目标总线 HAL 清单 |
| 延后项诊断 | 共享 VIN、安全锁、TX 确认、DM12 多帧、Dlt 格式/标准头、DET 细分 |
| 延后项存储 | NvM 数据集/代次/统计/缓存读、Fee/Ea 健康统计、Vbl A/B 回滚签名续传、Fls/Eep HAL 信息 |

## 6. 已知缺口（诚实登记）

- OS：Cortex-R 目标端口需要交叉工具链/目标板验证；`doc/porting-cortex-r.md`
  提供完整文件清单、上下文切换/启动/定时器/多核接线步骤。
- OS：Cortex-M 端口与 5 个 SoC 的平台适配已落地（`doc/porting-cortex-m.md`），
  仍需在目标交叉工具链/芯片上验证上下文切换汇编与寄存器定义。
- 目标板 HAL：`*_Hal_*` 弱符号需按 SoC 实现（定时器、看门狗、MPU/PMP 区域、
  核间 IPI；通信/网络管理/存储 HAL 清单见 `doc/porting-bsw-hal.md`）。
- 运行时：本机 Device Guard 限制执行未签名 exe；已通过 WSL/Linux 运行
  `tests/host` 全量用例与 ASan/UBSan 检查。
- BSW：目标板仍有弱符号 HAL 需接入实际收发器/PHY/存储介质；DoIP TLS 默认关闭，
  可通过 `DoIP_TlsSetProfile` 加载静态证书/PSK 后启用；IPv6 双栈默认开启可编译裁剪。
- BSW：网络管理通道数、周期与节点表为静态配置（见 `Bsw_Config.h` 与各模块头文件宏），
  量产需按 ECU 调整；J1939/OSEK/LIN 发送需接入目标板弱 HAL 或总线接口实现；J1939
  默认保持项目紧凑帧，标准 29-bit CAN ID/64-bit NAME 需通过 `J1939Nm_SetWireMode` 显式启用。
- BSW 标定与监控：Xcp 发送经 `Xcp_Hal_Transmit` 弱符号，目标板需接入 PduR/SoAd 与 CAN/以太网；
  PGM 默认使用静态 A/B 双区暂存，量产需按项目映射 Flash/Fee 持久落盘；Scm 的 OS 指标经
  `Scm_Hal_*`、内核钩子与 `Scm_ReportProtectionError/ReportDfxEvent/StoreDfxSnapshot` 注入，
  NV 映像经 `Scm_Hal_NvRead/Write` 映射到 NvM 块；OS 扩展通过 `OSEE_HAS_BSW_HOOKS` 弱桥联动
  DLT/Dem/XCP，目标若独立构建 BSW/OS 需自行实现对应弱钩子。
- BSW 安全栈：KeyM 默认使用静态模拟 NV 代次块（逻辑块 0x40..0x4F，每密钥两代），
  目标板需覆盖 `KeyM_Hal_ReadBlock/WriteBlock` 接入 NvM/HSM/Fee 并保证写入失败时旧代有效；
  `Fvm_Hal_TriggerKeyUpdate` 需接入密钥更新/新鲜度复位流程；`Crypto_Hal_GetEntropy`
  可接入硬件 TRNG；`IdsM_Hal_Alarm` 用于目标板告警上报。SecOC 发送路由固定 PDU 10
  （CanIf），E2E Profile 05 使用 `CSM_SERVICE_SECOC_CMAC`，调用前需完成密钥/服务初始化。


## 7. 多核 OS 实现与验证（补充）

- 基础类型：`CoreMaskType` 为 32 位核掩码，提供 `OS_CORE_ID_0`、`OS_CORE_ID_MASTER`
  与可配置 `OS_CORE_MAX_NUM`；单核场景继续通过 `OSEE_SINGLECORE` 完整裁剪。
- 控制块：KCB/KDB/CCB 补齐核掩码、非 AUTOSAR 核掩码、关机掩码、启动核计数、
  全局关机标志、核状态与每核 RPC/异步动作队列。
- 启动与关机：`StartCore`/`StartCoreSingle`/`StartNonAutosarCore` 完成主核权限、
  核 ID、重复启动与硬件失败检查；三屏障回调、硬件计数器一次性启动与
  `ShutdownAllCores` 关机广播/屏障汇合已接通。
- 跨核 RPC：白名单 5 类服务，队列由自旋锁保护；队满返回 `E_OS_CORE`，
  入队成功返回 `E_OS_SYS_RPC_REQUEST_PENDING`，目标核在安全点批量处理。
- 异步动作队列：支持激活任务、设置事件、终止任务异步投递，队列满返回
  `E_OS_CORE`，由目标核在调度点/中断退出/Idle 消费。
- 核间 HAL：通用、Cortex-M 与 AArch64 提供 owner+嵌套计数自旋锁、SGI/IPI
  信号及核启动钩子；AArch64 GICv2 SGIR 与 Cortex-M MSCM/IIRQ 路径已接入。
- 测试：`tests/mc/test_os_multicore.c` 7 项三核测试通过（ASan/UBSan）；既有
  `tests/host` 122 项通过；Cortex-M 语法检查 121 文件 0 失败。
