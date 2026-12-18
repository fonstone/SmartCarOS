# BSW 网络管理（Nm）栈补全实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [x]`) syntax for tracking.

**Goal:** 按《BSW 网络管理（Nm）完整实现规范（AUTOSAR CP 对齐）》补齐 SmartCarOs 网络管理栈：通用 Nm、CanNm、UdpNm、LinNm、J1939Nm/J1939Rm、OsekNM、PN/PNC 状态机与网关映射，并保持既有 API 兼容。

**Architecture:** 沿用 BSW 静态分配、`Lib_MemMap.h` 分节、`BSW_DET_REPORT` 参数校验；在现有模块上扩展统一状态机（BUS_SLEEP/PREPARE_BUS_SLEEP/READY_SLEEP/NORMAL + READY_BUS_SLEEP），通过 PduR/CanIf/LinIf/SoAd 与 ComM 联动，新增 `BSW/nm/Pnc` 作为 PN/PNC 公共模块。

**Tech Stack:** C99、现有 `Std_Types`/`ComStack_Types`/`Bsw_Config.h`、主机 WSL gcc 与 `tests/host` 测试框架。

**Spec:** `D:\01 Learning\Erika3\BSW 网络管理（Nm）完整实现规范（AUTOSAR CP 对齐）.md`

## Global Constraints

- UTF-8 无 BOM、LF、4 空格、行宽 <= 120、文件末尾单换行。
- 所有通道控制块、PNC 表、节点表、缓冲区静态分配，禁止动态内存。
- 代码/常量/运行态变量使用 `LIB_START_SEC_*` / `LIB_STOP_SEC_*` 与 `Lib_MemMap.h` 分节。
- API 入口做参数和未初始化校验，统一通过 `BSW_DET_REPORT`；保留现有公开 API 与既有测试语义。
- PN/PNC 位向量计算/解析、跨总线映射与 PNC 三态状态机（INACTIVE/ACTIVE/PREPARE_SLEEP）完整实现。

## Review Focus

- 定时器单位换算（ms / 主函数周期）误差与边界、重复报文阶段计数、状态非法跳转。
- 节点监控表满、短帧、PNC 位向量长度越界、PNC 超时与远端请求释放。
- CanNm/UdpNm/LinNm 控制字节/节点 ID/用户数据/PN 向量偏移与既有 API 兼容。
- J1939 地址声明冲突仲裁（NAME 优先级）、Cannot Claim、命令休眠与节点超时。
- OSEK NM 直接/环模式令牌传递、令牌丢失恢复与状态映射。
- PNC 跨总线映射、ComM 通道/PNC 联动、重复初始化不破坏其它模块状态。

---

### Task 1: 公共配置、PduR 状态查询与 Pnc 模块

**Files:**
- Modify: `BSW/Common/api/Bsw_Config.h`
- Modify: `BSW/com/ComM/api/ComM.h`、`BSW/com/ComM/src/ComM.c`
- Modify: `BSW/com/PduR/api/PduR.h`、`BSW/com/PduR/src/PduR.c`
- Create: `BSW/nm/Pnc/api/Pnc.h`、`BSW/nm/Pnc/src/Pnc.c`

**Interfaces:**
- ComM：`COMM_NUM_PNCS` 扩展为 16；保留 `ComM_RequestPNC/ReleasePNC/GetPNCStatus/SetPncChannelMapping`。
- PduR：新增 `boolean PduR_IsInitialized(void)`；新增 CanNm 路由源 18/19 → CanIf 6/7。
- Pnc：`Pnc_Init`、`Pnc_Request`、`Pnc_Release`、`Pnc_GetState`、`Pnc_MainFunction`、`Pnc_SetChannelMapping`、`Pnc_GetMappedChannels`、`Pnc_CalcTxPnVector`、`Pnc_ParseRxPnVector`、`Pnc_SetPrepareSleepTime`、`Pnc_SetRemoteTimeout`、`Pnc_GetStatistics`、`Pnc_GetVersionInfo`。

- [x] 实现 PNC 三态状态机（本地/远端请求、PREPARE_SLEEP 超时、远端请求超时）、按通道位图与位位置计算/解析 PN 向量，联动 ComM PNC 通道唤醒。
- [x] 增加 `test_nm_stack.c` 测试 PNC 请求/释放/跨通道映射/PN 向量解析与远端超时。

### Task 2: 通用 Nm 核心状态机补全

**Files:**
- Modify: `BSW/nm/Nm/api/Nm.h`、`BSW/nm/Nm/src/Nm.c`

**Interfaces:**
- 保留：`Nm_Init/MainFunction/NetworkRequest/NetworkRelease/GetState/GetVersionInfo`。
- 新增：`NM_STATE_READY_BUS_SLEEP`、`Nm_PassiveStartUp`、`Nm_SetNodeAddress`、`Nm_GetNodeAddress`、`Nm_RxIndication`、`Nm_GetPduData`、`Nm_SetUserData`、`Nm_GetPncVector`、`Nm_SetPncFilterMask`、`Nm_MainFunctionChannel`、`Nm_IsNodeOnline`、`Nm_GetStatistics`。

- [x] 按规范实现静态通道配置与五态状态机、重复报文阶段、报文超时/就绪休眠超时、节点在线表、控制字节/PN 向量解析、ComM_Nm 联动。
- [x] 测试完整状态流转、超时、被动唤醒、节点监控与 PN 向量。

### Task 3: CanNm 标准 NM PDU 与状态机

**Files:**
- Modify: `BSW/can/CanNm/api/CanNm.h`、`BSW/can/CanNm/src/CanNm.c`

**Interfaces:**
- 保留全部现有 API；新增 `CAN_NM_STATE_READY_BUS_SLEEP`、`CanNm_PassiveStartUp`、`CanNm_SetNodeId`、`CanNm_GetNodeId`、`CanNm_IsNodeOnline`、`CanNm_GetStatistics`。
- PDU 格式：byte0 控制字节（RepeatMessageRequest/NMDataBit/ReadySleepBit/WakeUpBit）、byte1 节点 ID、byte2..3 用户数据、byte4..7 PN 向量（与 UdpNm 4 字节 PNC 兼容；用户数据保留最多 4 字节兼容既有 API 时 PN 占末 2 字节方案需明确并同步测试）。 

- [x] 实现控制字节位定义、重复报文快速发送、报文/就绪休眠超时、节点 ReadySleep 监控与快速休眠、PN 解析、ComM/CanIf/PduR 联动。
- [x] 测试发送 PDU 字段、重复阶段、接收解析、节点就绪快速休眠与状态流转。

### Task 4: UdpNm 标准 PDU、PNC 与 SOME/IP-SD/ComM 协同

**Files:**
- Modify: `BSW/nm/UdpNm/api/UdpNm.h`、`BSW/nm/UdpNm/src/UdpNm.c`

**Interfaces:**
- 保留现有 API；新增 `UDPNM_STATE_READY_BUS_SLEEP`、`UdpNm_PassiveStartUp`、`UdpNm_SetNodeId/GetNodeId`、`UdpNm_GetStatistics`、`UdpNm_SetPncSdMapping`（可选联动 SomeIp SD Offer/StopOffer）。
- PDU：10 字节 = 控制字节 + 节点 ID + 4 字节用户数据 + 4 字节 PN 向量（大端）。

- [x] 实现标准控制字节、重复报文计数、周期/超时/就绪休眠时序、PNC 过滤与超时清理、ComM 通道/PNC 通知、SomeIp SD 协同钩子。
- [x] 更新旧 PNC 测试帧格式并补充 UdpNm PDU/时序/PNC 测试。

### Task 5: LinNm 主从角色与协议帧

**Files:**
- Modify: `BSW/lin/LinNm/api/LinNm.h`、`BSW/lin/LinNm/src/LinNm.c`

**Interfaces:**
- 保留现有 API；新增 `LINNM_STATE_READY_BUS_SLEEP`、`LinNm_SetRole/GetRole`（MASTER/SLAVE）、`LinNm_PassiveStartUp`、`LinNm_SetNodeId/GetNodeId`、`LinNm_GetPduData`、`LinNm_GetStatistics`。

- [x] 主节点周期/重复发送与控制字节，从节点不主动发送、按主节点控制字节/收发事件进入休眠或唤醒，LinIf 发送与 ComM 通知。
- [x] 测试主从行为、PDU 控制字段与状态机。

### Task 6: J1939Nm/J1939Rm 完整网络与资源管理

**Files:**
- Modify: `BSW/nm/J1939Nm/api/J1939Nm.h`、`BSW/nm/J1939Nm/src/J1939Nm.c`
- Modify: `BSW/nm/J1939Rm/api/J1939Rm.h`、`BSW/nm/J1939Rm/src/J1939Rm.c`

**Interfaces:**
- J1939Nm：新增 NAME 配置/读取、首选地址/当前地址、`J1939Nm_StartAddressClaim`、`J1939Nm_IsNodeOnline`、`J1939Nm_GetStatistics`、`J1939Nm_PassiveStartUp`；地址声明冲突按 NAME 优先级仲裁、Cannot Claim 后重试/换址、命令请求地址/休眠处理、节点监控超时。
- J1939Rm：保留现有 API；新增 `J1939Rm_Cancel`、`J1939Rm_SetBandwidthLimit`、`J1939Rm_GetStatistics`，按优先级调度/发送预算/取消与抢占统计。

- [x] 实现 J1939 地址声明仲裁、命令处理、节点监控与状态机；实现资源调度增强。
- [x] 补充地址冲突 (低 NAME 胜出)、请求地址、命令休眠、节点离线与 RM 优先级/带宽测试。

### Task 7: OsekNM 直接/环模式兼容

**Files:**
- Modify: `BSW/nm/OsekNM/api/OsekNM.h`、`BSW/nm/OsekNM/src/OsekNM.c`

**Interfaces:**
- 保留现有 API；新增 `OsekNM_SetMode/GetMode`（DIRECT/RING）、`OsekNM_SetRingConfig`、`OsekNM_SetNodeId/GetNodeId`、`OsekNM_PassiveStartUp`、`OsekNM_GetPduData`、`OsekNM_GetStatistics`。
- 环模式：令牌持有者发送，接收前驱节点环形报文后获得令牌；令牌丢失超时恢复并统计。

- [x] 实现 OSEK 报文/状态映射、直接模式周期发送、环模式令牌传递与丢失恢复、ComM 通知（如有）。
- [x] 补充直接/环模式与令牌丢失恢复测试。

### Task 8: 全量测试、文档与验收

**Files:**
- Modify: `tests/host/test_main.c`、`tests/host/test_comm_stack.c`（UdpNm 新格式适配）
- Create: `tests/host/test_nm_stack.c`
- Modify: `README.md`、`doc/SmartCarOs-Module-Matrix.md`、`doc/SmartCarOs-Rebuild-Plan.md`

- [x] 运行全量主机测试（含 ASan/UBSan）、`tools/check_syntax.ps1`、`tools/check_standard.ps1`、`tools/build_host.ps1`、`tools/check_cortex_m_syntax.ps1`，修复所有告警/违规。
- [x] 更新模块矩阵、重建计划与 README 验收记录，登记剩余已知限制。
