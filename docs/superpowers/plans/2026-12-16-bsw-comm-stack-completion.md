# BSW 通信栈补全实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 按《BSW 通信栈完整实现规范（AUTOSAR CP 对齐）》补齐 SmartCarOs BSW 通信栈功能，重点完成 Eth / TcpIp / SoAd / SOME/IP / SOME/IP-SD / DoIP，并同步完善 PduR、Com、ComM、IpduM、ComXf、网络管理与 CAN/LIN 基础链路。

**Architecture:** 保持现有按 `BSW/<cluster>/<Module>/{api,src}` 分层、静态分配、`Lib_MemMap.h` 分节、`BSW_DET_REPORT` 参数校验的工程范式；所有新增能力通过公开头文件扩展与原 API 兼容，不引入动态内存。

**Tech Stack:** C99、现有 `Std_Types`/`ComStack_Types`/`Bsw_Config.h`、`qn_*` 可选轻量 libc、主机 gcc 语法/链接验证与 `tests/host` 测试框架。

**Spec:** `D:\01 Learning\Erika3\BSW 通信栈完整实现规范（AUTOSAR CP 对齐）.md`

## Global Constraints

- UTF-8 无 BOM、LF、4 空格、行宽 <= 120、文件末尾单换行。
- 所有缓冲、套接字、配置表、状态变量静态分配，禁止 malloc/free。
- 代码/常量/运行态变量使用 `LIB_START_SEC_*` / `LIB_STOP_SEC_*` 与 `Lib_MemMap.h` 分节。
- API 入口做参数和未初始化校验，统一通过 `BSW_DET_REPORT`；公开 API 返回 `Std_ReturnType`（状态读取/void 回调除外）。
- 保持现有公开 API 与已存在测试（`tests/host/test_bsw.c`）语义兼容。
- 模块私有符号使用模块前缀 `static`；不破坏 ATOSAR 模块命名前缀。

## Review Focus

- 收发队列满、帧长越界、部分分片、空载荷、NULL 指针不得越界或死循环。
- TCP 重传、乱序/重复段、连接关闭与自动重连不能泄漏套接字状态。
- SoAd/SOME/IP 的 PDU 与套接字映射、源地址过滤、SessionId 匹配和版本不匹配处理正确。
- 大端/小端信号打包与现有 `test_com_rx` 结果一致。
- 编译开关关闭时不得残留未使用变量告警；全量语法检查零失败。

---

### Task 1: 公共配置与 PduR 路由/网关/TP

**Files:**
- Modify: `BSW/Common/api/Bsw_Config.h`
- Modify: `BSW/com/PduR/api/PduR.h`
- Modify: `BSW/com/PduR/src/PduR.c`

**Interfaces:**
- 保留：`PduR_Init/DeInit/Transmit/ComTransmit/DcmTransmit/SoAdTransmit/SecOCTransmit/CanIfRxIndication/CanIfTxConfirmation/LinIfRxIndication/EthIfRxIndication/EnableRouting/GetVersionInfo` 及 CanTp 回调签名。
- 新增：`PduR_RxIndication`、`PduR_SoAdRxIndication`、`PduR_SoAdTxConfirmation`、`PduR_LinIfTxConfirmation`、`PduR_EthIfTxConfirmation`、`PduR_SoAdStartOfReception/CopyRxData/RxIndication/TxConfirmation`（SoAd TP 走现有 TP 缓冲池）。
- 配置：`PDUR_MAX_DEST_PER_SRC`、`PDUR_ROUTE_DIR_TX/RX/GW`；修复 `EnableRouting` 越界检查（按 `BSW_CFG_PDUR_MAX_PDU`）。

- [ ] 设计静态路由表为源 PDU 索引的多目标条目，保留 PDU 0..12 原有路由语义，增加多目标分发与网关转发示例路由。
- [ ] 实现 RX 路由（Com/Dcm/SecOC/CanTp/IpduM）、网关转发静态缓冲/直发、TP RX/TX 缓冲拷贝。
- [ ] 编译 PduR 并回归现有 Com/Can 链路测试。

### Task 2: Com 信号层完善

**Files:**
- Modify: `BSW/com/Com/api/Com.h`
- Modify: `BSW/com/Com/src/Com.c`

**Interfaces:**
- 新增：`Com_PackSignal(uint8 *pduBuf, uint16 bitPos, uint8 bitLen, uint32 value, boolean isBigEndian)`、`Com_UnpackSignal(const uint8 *pduBuf, uint16 bitPos, uint8 bitLen, boolean isBigEndian)`。
- 新增：`Com_GetSignalUpdateFlag(Com_SignalIdType)`、`Com_ResetSignalUpdateFlag(Com_SignalIdType)`、`Com_RegisterRxCallback(Com_SignalIdType, void (*)(Com_SignalIdType))`、`Com_DeInit` 已有。
- 扩展 `Com_SignalConfigType`：在末尾增加 `boolean isBigEndian`（不改变现有前序字段顺序）。

- [ ] 支持大端/小端任意位宽打包/解包；现有 16 个信号配置使用小端保持回归兼容。
- [ ] 补全更新位标志、信号失效、影子信号、I-PDU 组启停对收发的约束、元数据发送、周期发送计数器。
- [ ] 接收指示按现有映射兼容，额外支持调用 Rx 回调并保存更新状态。
- [ ] 编译并回归 `test_com_rx` / `test_com_tx_chain`。

### Task 3: ComM / IpduM / ComXf 补全

**Files:**
- Modify: `BSW/com/ComM/{api/ComM.h,src/ComM.c}`
- Modify: `BSW/com/IpduM/{api/IpduM.h,src/IpduM.c}`
- Modify: `BSW/com/ComXf/{api/ComXf.h,src/ComXf.c}`

**Interfaces:**
- ComM：保留现有 API；增加 `ComM_GetBusState`/`ComM_SetMaxComMode`（或等价）以及 PNC→通道映射/PNC 请求联动；修正请求释放与多请求方仲裁（用户请求状态不再只能升不能降）。
- IpduM：增加子 PDU 配置/多路选择组帧 API（如 `IpduM_AddPdu`/`IpduM_MainFunctionRx`、`IpduM_TxConfirmation`），保留现有容器 API 行为。
- ComXf：增加线性缩放/偏移转换 API（`ComXf_ApplyLinear`/`ComXf_GetTransform` 等）与枚举映射，同时保留现有头+CRC 序列化接口。

- [ ] 实现多请求方仲裁和 PNC 映射联动总线模式。
- [ ] 实现 IpduM 复用组帧/拆帧与 PduR 交互。
- [ ] 实现 ComXf 转换能力并保持 `test_comxf` 通过。

### Task 4: Eth / EthIf / EthSM / EthTSyn

**Files:**
- Modify: `BSW/eth/Eth/{api/Eth.h,src/Eth.c}`
- Modify: `BSW/eth/EthIf/{api/EthIf.h,src/EthIf.c}`
- Modify: `BSW/eth/EthSM/{api/EthSM.h,src/EthSM.c}`
- Modify: `BSW/eth/EthTSyn/{api/EthTSyn.h,src/EthTSyn.c}`

**Interfaces:**
- 将 `ETH_FRAME_SIZE` 扩为以太网标准帧上限（含 VLAN 预留），保留 `Eth_Transmit` 等现有 API；增加优先级发送、链路状态读取/设置、HAL 弱符号 `Eth_Hal_GetLinkState`/`Eth_Hal_SetControllerMode`。
- EthIf：保留 `EthIf_Transmit/RxIndication/TxConfirmation/SetControllerMode/RegisterRxHandler`；增加 `EthIf_TransmitEx`（目的 MAC/VLAN/PCP 参数）、`EthIf_MainFunction`、`EthIf_DeInit`、`EthIf_GetLinkState`、统计/错误计数；实现 802.1Q VLAN 插入/剥离/过滤、多优先级静态发送队列、接收缓冲池、按类型分流（非 raw 传载荷，raw 传整帧）。
- EthSM：保留网络状态 API/值；增加控制器状态 `OFF/PRE_SLEEP/READY/ACTIVE/LINK_DOWN` 与链路轮询/恢复，主函数通知 ComM。
- EthTSyn：保留现有同步/收发/GetTime API 和 20 字节兼容格式；增加主从角色、Follow_Up/延迟测量/时钟漂移率与 StbM 更新状态。

- [ ] Eth/EthIf VLAN、优先级队列、收发路径与统计实现。
- [ ] EthSM 状态机与链路故障处理实现。
- [ ] EthTSyn 扩展与向后兼容解析。

### Task 5: TcpIp 轻量协议栈与 AUTOSAR API

**Files:**
- Modify: `BSW/eth/TcpIp/api/TcpIp.h`
- Modify: `BSW/eth/TcpIp/src/TcpIp.c`

**Interfaces:**
- 保留：`TcpIp_Init/MainFunction/OpenSocket/CloseSocket/Send/Receive/Hal_Transmit/GetVersionInfo`。
- 新增 AUTOSAR 风格：`TcpIp_DeInit`、`TcpIp_Socket`、`TcpIp_Bind`、`TcpIp_SendTo`、`TcpIp_Connect`、`TcpIp_TcpListen`、`TcpIp_TcpTransmit`、`TcpIp_TcpClose`、`TcpIp_RxIndication(PduIdType RxPduId, const PduInfoType*)`、`TcpIp_GetSocketState`、`TcpIp_RegisterSocketCallback`、`TcpIp_AddStaticArpEntry`、`TcpIp_GetStatistics`。
- 类型：`TcpIp_SockType`、`TcpIp_SockAddrType`、`TcpIp_SockIdType`、TCP 状态常量、地址辅助宏；默认本机 IP/掩码/网关静态配置。

- [ ] 实现 Ethernet payload 输入：ARP、IPv4 校验/分片重组、UDP、ICMP echo、TCP（SYN/SYN-ACK/ACK、数据序列/确认、重传、FIN/RST 关闭状态机）。
- [ ] 实现静态套接字池、UDP 收发回调/队列、TCP 客户端连接/服务端监听与连接回调、ARP 缓存/挂起包/老化。
- [ ] 保留旧 `OpenSocket/Send/Receive` 回环行为（legacy 套接字），新增栈 API 走真实协议并支持回环投递。

### Task 6: SoAd 套接字适配层

**Files:**
- Modify: `BSW/eth/SoAd/{api/SoAd.h,src/SoAd.c}`

**Interfaces:**
- 保留：`SoAd_Init/MainFunction/Transmit/RxIndication/GetSocketId/GetVersionInfo`。
- 新增：`SoAd_DeInit`、`SoAd_IfTransmit`、`SoAd_TransmitTo`、`SoAd_RxIndicationFromSocket`、`SoAd_TxConfirmation`、`SoAd_RegisterRxHandler`、`SoAd_GetConnectionState`、`SoAd_RequestConnection`、`SoAd_CloseConnection`、`SoAd_GetStatistics`。
- 配置结构按规范包含本地/远端地址、TCP/UDP、客户端/服务端、自动重连、TX 头长度、RX 源地址过滤。

- [ ] 实现静态套接字表、PDU↔套接字映射（保留 PDU 0..7 原有端口语义，扩展 DoIP UDP 等 PDU）。
- [ ] 实现发送头拼接、UDP 目标地址发送、TCP 连接态发送/自动重连/监听、连接状态回调。
- [ ] 实现接收源地址过滤、RX 头处理、上送注册处理器或 `PduR_SoAdRxIndication`，并补发送确认。

### Task 7: SOME/IP / SOME/IP-SD / SomeIpNm

**Files:**
- Modify: `BSW/eth/SomeIp/{api/SomeIp.h,src/SomeIp.c}`
- Create: `BSW/nm/SomeIpNm/{api/SomeIpNm.h,src/SomeIpNm.c}`

**Interfaces:**
- 保留：`SomeIp_Init/MainFunction/Send/SendMessage/Receive/GetVersionInfo`。
- 新增规范 API：`SomeIp_SendRequest`、`SomeIp_SendResponse`、`SomeIp_SendNotification`、`SomeIpSd_OfferService`、`SomeIpSd_FindService`、`SomeIpSd_StopOfferService`、`SomeIpSd_SubscribeEventgroup`、`SomeIp_RxIndication`、`SomeIp_RegisterMethodHandler`、`SomeIp_RegisterResponseHandler`、`SomeIp_RegisterEventHandler`、序列化/反序列化基础类型辅助、`SomeIp_GetStatistics`。
- 类型：服务实例、方法/事件配置、SD 配置、头部结构、SD Entry/Option 编解码。

- [ ] 实现标准 16 字节头编解码、协议/接口版本与长度校验、返回码/错误响应。
- [ ] 实现客户端请求 pending 表（按 Service/Method/ClientId/SessionId 匹配）与超时/回调；服务端方法分发与自动响应；事件发布与订阅分发。
- [ ] 实现 SOME/IP-SD 报文（Offer/Find/StopOffer/Subscribe/Ack/Nack、Entry+Option、IPv4 Endpoint Option、TTL/周期 Offer、远端服务缓存），并通过 SoAd PDU 收发。
- [ ] 实现 SomeIpNm 服务级网络管理（服务可用/订阅唤醒通道并联动 ComM），提供 Init/MainFunction/服务通知 API。

### Task 8: DoIP 与 DDS 补全

**Files:**
- Modify: `BSW/eth/DoIP/{api/DoIP.h,src/DoIP.c}`
- Modify: `BSW/eth/Dds/{api/Dds.h,src/Dds.c}`

**Interfaces:**
- DoIP：保留现有 API/常量；增加 Alive Check 0x0007/0x0008、Power Mode 0x4001-0x4003、`DoIP_SendVehicleAnnouncement`、`DoIP_EnableTls`/`DoIP_GetTlsState`（受 `BSW_CFG_DOIP_TLS_ENABLE` 门控），源地址/逻辑地址过滤与 SoAd UDP/TCP PDU 集成。
- DDS：保留现有 API；扩展 DomainParticipant/Publisher/Subscriber/Topic/DataWriter/DataReader 静态实体与 QoS（可靠性、历史深度、deadline/liveliness），支持样本历史与 RTPS 报文头/数据序列化辅助。

- [ ] DoIP 新增载荷类型/连接管理/车辆公告/地址过滤/TLS 门控，保持既有车辆识别、路由激活、诊断透传和超时关闭。
- [ ] DDS 增加实体/QoS/历史缓存与 RTPS 序列化发送入口，保持既有 Publish/Subscribe 行为。

### Task 9: Nm / UdpNm 与 CAN/LIN 缺口

**Files:**
- Modify: `BSW/nm/UdpNm/{api/UdpNm.h,src/UdpNm.c}`
- Modify: `BSW/nm/Nm/{api/Nm.h,src/Nm.c}`
- Modify: `BSW/can/CanIf`、`CanTp`、`CanNm`、`CanSM` 必要处
- Modify: `BSW/lin/LinIf`、`LinTp`、`LinNm` 必要处

**Interfaces:**
- UdpNm：保留现有 API；增加 PDU 经 PduR/SoAd 的收发回调；PNC 位向量联动 ComM（`ComM_RequestPNC/ReleasePNC`）；完善 repeat/timeout/wait-sleep 状态机。
- CanIf：补齐取消发送/模式检查/配置化 HOH 映射；CanTp：实现流控 FC/BS/STmin/序列号校验/超时；CanNm：NM 报文内容与 PNC 上报；LinIf：调度表/主从接口。

- [ ] UdpNm/Nm 状态机与 ComM/PNC 联动补全。
- [ ] CAN/LIN 关键缺口补全并保持现有测试路径。

### Task 10: 测试、文档与全量验证

**Files:**
- Create/Modify: `tests/host/test_comm_stack.c`（或加入 `test_bsw.c`）
- Modify: `README.md`、`doc/SmartCarOs-Module-Matrix.md`、`doc/SmartCarOs-Rebuild-Plan.md`
- Verify: `tools/check_syntax.ps1`、`tools/check_standard.ps1`、`tools/build_host.ps1`

- [ ] 为 PduR 多目标/网关、Com 大端/更新位、EthIf VLAN/EthSM、TcpIp ARP/UDP/TCP、SoAd 过滤/重连、SOME/IP RPC/SD、DoIP、Nm/PNC 增加主机测试。
- [ ] 运行语法扫描、规范扫描、全量主机编译；修复所有告警与违规。
- [ ] 更新模块矩阵与验收记录，诚实登记仍需目标硬件验证的缺口。
