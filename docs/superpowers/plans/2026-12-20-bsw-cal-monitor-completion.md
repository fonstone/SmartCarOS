# BSW 标定与监控栈完整实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 按《BSW 标定与监控完整实现规范（AUTOSAR CP 对齐）》补全 SmartCarOs 标定（Xcp）与系统监控（Scm，规范中监控模块按项目约定命名 Scm）能力，保持既有公开 API、主机测试与编码规范兼容。

**Architecture:** Xcp 保留现有命令/DAQ/标定页/PGM API，扩展 CAN/Ethernet 双传输层、资源权限与诊断互斥、标准种子密钥解锁、可配置 DAQ 周期/事件触发与时间戳、A/B 双区 PGM 安全提交/校验/统计，并开放只读可观测内存区供监控指标映射；Scm 保留现有 CPU/调度/ISR/性能采样 API，补齐任务执行时间、ISR 执行时间/嵌套、栈峰值、调度时延与抢占、阈值告警（Dlt/Dem）、NvM 峰值/故障持久化与 XCP 指标区绑定。

**Tech Stack:** C99、`Std_Types`/`ComStack_Types`/`Bsw_Config.h`、`LIB_START_SEC_*` 分节、主机 gcc/WSL 测试框架。

**Spec:** `D:\01 Learning\Erika3\BSW 标定与监控完整实现规范（AUTOSAR CP 对齐）.md`

## Global Constraints

- UTF-8 无 BOM、LF、4 空格、行宽 <= 120、文件末尾单换行。
- 所有 DAQ 条目/缓冲、统计、配置表、PGM 双区、NV 映射静态分配，禁止动态内存。
- 使用 `LIB_START_SEC_*`/`LIB_STOP_SEC_*` 与 `Lib_MemMap.h` 分节，参数错误统一 `BSW_DET_REPORT`。
- 不使用历史监控命名（V 开头旧名）；监控模块统一前缀 `Scm_`，标定模块前缀 `Xcp_`。
- 既有 `Xcp_*` 与 `Scm_*` 公开 API 与测试语义保持兼容，新能力通过显式 API/配置启用。

## Review Focus

- XCP 未连接/未解锁/资源互斥（编程模式禁 CAL 读写、诊断锁）下的拒绝路径与 Det。
- CAL 读写 MTA 自增/越界、SHORT_UPLOAD/DOWNLOAD、标定页切换与标准/兼容 SET_MTA 布局。
- 周期/事件 DAQ 触发时刻误差 ≤5%、DTO 采样值一致、时间戳与 CAN/Eth 帧长限制。
- PGM 双区暂存/校验失败不切换/提交后回读与越界拒绝。
- Scm 任务/ISR/栈/调度指标精度、阈值 Dlt+Dem 告警、掉电恢复峰值/故障次数、XCP 只读映射。

---

### Task 1: XCP 传输层、会话与内存映射扩展

**Files:**
- Modify: `BSW/cal/Xcp/api/Xcp.h`、`BSW/cal/Xcp/src/Xcp.c`
- Modify: `BSW/Common/api/Bsw_Config.h`

- [x] 增加 CAN/Ethernet 传输模式、1500 字节帧缓冲、CAN/Eth Rx 回调与发送接口，传输长度校验与统计。
- [x] 增加通用内存区域注册（只读/可写/地址扩展），支持标定页、编程区与 Scm 可观测区域映射。
- [x] 标准 SET_MTA（含地址扩展）与兼容 6 字节布局、MTA/MTAExt、标定页/会话/保护状态查询 API。
- [x] 补充传输切换测试：CAN 长度限制、Eth 大帧读写、只读区域写拒绝、未连接拒绝。

### Task 2: XCP 安全访问、资源互斥与命令补全

**Files:**
- Modify: `BSW/cal/Xcp/api/Xcp.h`、`BSW/cal/Xcp/src/Xcp.c`

- [x] GET_SEED/UNLOCK 多资源独立解锁、错误密钥计数与访问等级；新增显式资源锁定与诊断会话互斥锁。
- [x] 编程模式禁止 CAL 读写/页切换；诊断锁拒绝受保护命令；新增 PROGRAM_VERIFY 命令与错误码。
- [x] 补充安全访问测试：未解锁拒绝、错误密钥失败、正确密钥解锁对应资源、诊断锁/编程模式互斥。

### Task 3: XCP DAQ 高速采集补全

**Files:**
- Modify: `BSW/cal/Xcp/api/Xcp.h`、`BSW/cal/Xcp/src/Xcp.c`

- [x] 扩展 DAQ 列表配置（周期 ms、事件通道、优先级、预分频、时间戳）与公开配置/条目设置 API。
- [x] 周期触发按主函数周期计时，事件触发 `Xcp_Daq_TriggerEvent`，保留旧 API 预分频兼容；DTO 支持时间戳尾字段。
- [x] 补充周期/事件触发测试：周期误差、采样值与内存一致、事件通道过滤、时间戳、CAN/Eth DTO 长度限制。

### Task 4: XCP PGM 双区编程与校验

**Files:**
- Modify: `BSW/cal/Xcp/api/Xcp.h`、`BSW/cal/Xcp/src/Xcp.c`

- [x] 双区（active/staging）编程缓冲：PROGRAM_START/CLEAR/PROGRAM/RESET 仅在提交时切换有效区，异常前旧区保持。
- [x] PROGRAM_VERIFY（CRC32）与状态查询 API；编程后回读校验。
- [x] 补充 PGM 测试：权限拒绝、越界拒绝、校验错误、提交后回读、暂存期间有效区不变。

### Task 5: Scm 运行监控补全

**Files:**
- Modify: `BSW/cal/Scm/api/Scm.h`、`BSW/cal/Scm/src/Scm.c`
- Modify: `BSW/services/EcuM/src/EcuM.c`

- [x] 配置表与运行统计：CPU 负载千分比/峰值、任务执行/激活/阻塞、ISR 次数/最大时间/嵌套、栈峰值、调度切换/抢占/就绪峰值/最大时延/优先级反转。
- [x] 钩子 API：Idle/Total tick、任务切入/切出/阻塞、ISR 进入/退出；弱 HAL 时钟/任务栈/ISR 栈/抢占/调度时延/NV 读写与默认模拟。
- [x] 阈值告警联动 Dlt/Dem；周期日志；NvM 峰值与故障次数持久化/恢复、格式化/刷新 API。
- [x] 新增 XCP 可观测指标区与 `Scm_BindXcp`，EcuM 初始化顺序绑定；补充 XCP 读取 Scm 指标测试。

### Task 6: 集成测试、文档与验收

**Files:**
- Create: `tests/host/test_cal_stack.c`
- Modify: `tests/host/test_main.c`
- Modify: `README.md`、`doc/SmartCarOs-Architecture.md`、`doc/SmartCarOs-Module-Matrix.md`、`doc/SmartCarOs-Rebuild-Plan.md`、`doc/porting-bsw-hal.md`

- [x] 全量主机测试、ASan/UBSan、语法/规范/Cortex-M 语法扫描与主机构建通过。
- [x] 更新验收矩阵、架构数据流、HAL 清单与本计划勾选记录。

## Completion Record

- 新增 `tests/host/test_cal_stack.c` 4 项用例，注册到 `test_main.c::run_cal_stack_tests`。
- 全量主机测试：82 tests, 0 failure（WSL gcc，含 ASan/UBSan）。
- `check_syntax.ps1`：83 文件 0 失败；`check_standard.ps1`：424 文件 0 违规；
  `check_cortex_m_syntax.ps1`：98 文件 0 失败；`build_host.ps1`：88 源文件链接成功。
