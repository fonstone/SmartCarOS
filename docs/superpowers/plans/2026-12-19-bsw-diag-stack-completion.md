# BSW 诊断栈完整实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** 按《BSW 诊断栈完整实现规范（AUTOSAR CP 对齐）》补全 SmartCarOs 诊断栈：Dcm/Dem/FiM/Dlt/Det/J1939Dcm/DoIP，并保持现有公开 API 与测试语义兼容。

**Architecture:** 沿用 BSW 静态分配、`Lib_MemMap.h` 分节、`BSW_DET_REPORT` 参数校验；Dcm 继续作为 DSL/DSD/DSP 统一入口，Dem 作为事件/DTC/冻结帧/NvM 核心，FiM/Dlt/Det/J1939Dcm 围绕 Dem 与 Dcm 协同，DoIP 作为诊断传输适配层与 Dcm 端到端互通。

**Tech Stack:** C99、现有 `Std_Types`/`ComStack_Types`/`Bsw_Config.h`、主机 WSL gcc 与 `tests/host` 测试框架。

**Spec:** `D:\01 Learning\Erika3\BSW 诊断栈完整实现规范（AUTOSAR CP 对齐）.md`

## Global Constraints

- UTF-8 无 BOM、LF、4 空格、行宽 <= 120、文件末尾单换行。
- 所有会话/事件/缓冲区/配置表/日志环静态分配，禁止动态内存。
- 代码/常量/运行态变量使用 `LIB_START_SEC_*` / `LIB_STOP_SEC_*` 与 `Lib_MemMap.h` 分节。
- API 入口做参数/未初始化校验，统一通过 `BSW_DET_REPORT`；保留现有公开 API 与既有测试语义。
- 保持现有 DTC 状态字节位定义（bit3 confirmedDTC 等）与既有 Dcm/Dem 接口兼容。
- 诊断功能对齐 AUTOSAR CP / ISO 14229 / ISO 13400 / SAE J1939-73；定时误差 <= 5%。

## Review Focus

- P2/P2*/S3 定时边界、0x78 待处理响应、会话超时回默认并清安全等级。
- 安全访问多等级种子/密钥、错误密钥/顺序错误 NRC、未解锁高权限服务 0x33。
- DTC 去抖/恢复/老化/冻结帧/NvM 掉电恢复、状态位逐位变化与 FiM 联动。
- Dlt 环形缓冲满覆盖、日志级别过滤、Det 错误入日志、J1939 DM1/DM2 多帧与 DM12。
- DoIP 诊断请求到 Dcm 再返回 DoIP 的端到端路由、短帧/错误长度与协议版本校验。

---

### Task 1: Dcm DSL/DSD/DSP 与 DoIP 响应路由补全

**Files:**
- Modify: `BSW/diag/Dcm/api/Dcm.h`、`BSW/diag/Dcm/src/Dcm.c`
- Modify: `BSW/eth/DoIP/api/DoIP.h`、`BSW/eth/DoIP/src/DoIP.c`
- Create/Modify: `tests/host/test_diag_stack.c`、`tests/host/test_main.c`

**Interfaces:**
- 保留：`Dcm_Init/DeInit/MainFunction/RxIndication/SetActiveSession/GetActiveSession/GetSecurityLevel/GetVersionInfo/Hal_Reset`。
- 新增：`DCM_SAFETY_SYSTEM_SESSION=0x04`、`DCM_SECURITY_LEVEL_3=0x03`、常用 NRC 常量、`Dcm_TxConfirmation(PduIdType TxPduId, Std_ReturnType Result)`。
- 新增：`Dcm_RequestPending(uint8 sid)`（用于 DSP 返回 pending 时发送 0x78 并启动 P2*）。
- DoIP 请求以专用源 PDU 号进入 Dcm，Dcm 响应经 `DoIP_Transmit` 返回对应连接。

- [x] 实现会话 0x04、安全等级 3（0x05/0x06）、P2/P2* 边界修正、0x19 子功能 0x04/0x06、0x11 子功能 0x04、`Dcm_TxConfirmation`。
- [x] 实现 DoIP->Dcm->DoIP 端到端响应路由与规范兼容 API 别名（`DoIP_UdpRxIndication`/`DoIP_TcpRxIndication`/`DoIP_TcpConnState`/`DoIP_SendDiagResp`）。
- [x] 补充 Dcm/DoIP 单元测试并确认既有测试通过。

### Task 2: Dem 事件状态机、冻结帧与持久化补全

**Files:**
- Modify: `BSW/diag/Dem/api/Dem.h`、`BSW/diag/Dem/src/Dem.c`

**Interfaces:**
- 保留：现有 `Dem_Init/DeInit/MainFunction/ReportErrorStatus/GetEventStatus/GetNumberOfDTC/GetDTCByIndex/ClearDTC/GetDTCStatus/GetFreezeFrame/GetVersionInfo`。
- 新增：`Dem_CycleEnd`、`Dem_ClearDtc`（兼容别名）、`Dem_GetFreezeFrameData(uint32 DtcCode, uint8 FrameNum, uint8 *pData, uint16 *pDataLen)`、`Dem_GetExtendedData(uint32 DtcCode, uint8 *pData, uint8 *pDataLen)`。
- 冻结帧保存状态/去抖/失败次数/时间戳；状态变化通知 `FiM_EventStatusUpdate`。

- [x] 实现双向去抖、老化/CycleEnd、状态位完整维护、冻结帧/扩展数据读取、NvM 恢复与持久化。
- [x] 补充 Dem 单元测试覆盖瞬时故障、确认、恢复、老化、冻结帧、掉电恢复。

### Task 3: FiM 事件驱动抑制与 Dlt/Det 补全

**Files:**
- Modify: `BSW/diag/FiM/api/FiM.h`、`BSW/diag/FiM/src/FiM.c`
- Modify: `BSW/diag/Dlt/api/Dlt.h`、`BSW/diag/Dlt/src/Dlt.c`
- Modify: `BSW/Common/api/Det.h`、`BSW/Common/src/Det.c`

**Interfaces:**
- FiM 保留现有 API，新增 `FiM_EventStatusUpdate(Dem_EventIdType EventId, uint8 Status)`、`FiM_GetInhibitedCount(uint16 *count)`；故障时抑制、恢复后解除。
- Dlt 保留现有 API，新增 `Dlt_SendBinary`、`Dlt_SetSeverityThreshold`、`Dlt_GetLostCount`、`Dlt_GetStatistics`、`Dlt_Log`（兼容文本日志入口）。
- Det 保留现有 API，`Det_ReportError` 在 Dlt 已初始化时记录错误日志。

- [x] 实现 FiM 事件联动与 Dlt 过滤/统计/二进制日志，补充 Det-Dlt 联动。
- [x] 补充 FiM/Dlt/Det 测试。

### Task 4: J1939Dcm DM 报文与请求处理补全

**Files:**
- Modify: `BSW/diag/J1939Dcm/api/J1939Dcm.h`、`BSW/diag/J1939Dcm/src/J1939Dcm.c`
- Modify: `BSW/com/PduR/src/PduR.c`（如需 J1939Dcm 路由）

**Interfaces:**
- 保留现有 API；新增 DM12 常量/发送支持、`J1939Dcm_GetStatistics`、`J1939Dcm_SetBroadcastPeriod`。
- 支持 DM1/DM2 多帧遍历、DM3/DM11 清除、请求 PGN 0xEA00 解包、DM12 响应。

- [x] 实现多 DTC 分帧、灯状态、DM12 与请求 PGN 处理，补充测试。

### Task 5: 全量测试、文档与验收

**Files:**
- Modify: `README.md`、`doc/SmartCarOs-Module-Matrix.md`、`doc/SmartCarOs-Rebuild-Plan.md`、`doc/SmartCarOs-Architecture.md`

- [x] 运行全量主机测试（含 ASan/UBSan）、`tools/check_syntax.ps1`、`tools/check_standard.ps1`、`tools/build_host.ps1`、`tools/check_cortex_m_syntax.ps1`。
- [x] 更新文档验收记录与已知限制，提交分支并完成最终审查。
