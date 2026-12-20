# BSW 延后项完整补全实现计划

**Goal:** 完成通信栈、网络管理栈、诊断栈、存储栈已登记的 27 项延后项，保持既有公开 API、测试语义和验收门禁兼容。

**Baseline:** `1856c86` on `feature/bsw-deferred-items-completion`（前序诊断栈基线）。
**Spec:** 各 BSW 完整实现规范、`README.md` 与模块矩阵中的已登记延后项。

## Global Constraints
- C99、静态分配、`Lib_MemMap.h` 分节、`BSW_DET_REPORT` 参数校验。
- UTF-8/LF/4 空格/行宽 <= 120/文件末尾单换行。
- 既有公开 API、DTC 状态位布局、NM 状态数值、PDU 长度、DoIP 车辆公告类型、J1939 紧凑默认格式保持兼容。
- 新能力默认不改变旧行为，通过显式配置/API 启用。

## Work Packages

### WP1 存储栈（STOR-01..07）
- [x] STOR-01 NvM 多块数据集/大块持久化
- [x] STOR-02 多块写入代次与原子提交
- [x] STOR-03 Fee/Ea 磨损健康统计与容量配置
- [x] STOR-04 NvM 同步/缓存读取 API，Dem 去 MemIf 旁路
- [x] STOR-05 Vbl 双区回滚、签名校验、防回滚、断点续传
- [x] STOR-06 Fls/Eep 目标 HAL 与健康统计
- [x] STOR-07 NvM 运行时统计、队列水位、重试与块状态查询

### WP2 诊断栈（DIAG-01..07）
- [x] DIAG-01 Dem/Dlt DET 错误码细分
- [x] DIAG-02 Dlt 格式化宽度/精度/长度修饰符与标准 DLT 头
- [x] DIAG-03 Dcm F190 VIN 与 DoIP 公告统一数据源
- [x] DIAG-04 SecurityAccess 失败计数/锁定/延时 NRC 0x36/0x37
- [x] DIAG-05 Dcm TX 确认链路（PduR/CanTp/SoAd/DoIP）
- [x] DIAG-06 J1939Dcm DM12 完整设备标识多帧、DM11 清除策略
- [x] DIAG-07 Dcm 长响应与 DoIP 大报文流式联动

### WP3 网络管理栈（NM-01..04）
- [x] NM-01 J1939Nm/OsekNM 定时阈值按主函数周期换算
- [x] NM-02 CanNm/OsekNM/CanNm 通道映射与 ComM/CanIf/PduR 统一
- [x] NM-03 J1939 标准 29-bit ID/64-bit NAME 可选线格式
- [x] NM-04 目标板总线 HAL 适配接口与弱符号接入

### WP4 通信栈（COMM-01..09）
- [x] COMM-01 TcpIp 多连接监听/并发连接
- [x] COMM-02 DoIP TLS 握手/证书/加密记录层
- [x] COMM-03 TcpIp IPv6 双栈/NDP/ICMPv6/UDP/TCP
- [x] COMM-04 SOME/IP TP 分片与重组
- [x] COMM-05 DDS RTPS 发现/可靠传输/UDP 适配
- [x] COMM-06 EthTSyn 完整 gPTP 延迟/BMCA/漂移
- [x] COMM-07 DoIP TCP 流式拆包/粘包/发送队列
- [x] COMM-08 PduR TX 确认按源所有者分发
- [x] COMM-09 目标板通信 HAL 适配接口与弱符号接入

### WP5 回归与文档
- [x] 新增主机测试覆盖全部 27 项
- [x] WSL 全量正常 + ASan/UBSan
- [x] `tools/build_host.ps1`、`check_syntax`、`check_standard`、`check_cortex_m_syntax`
- [x] 更新 README、模块矩阵、重建计划

## Test Commands
- WSL: `bash /mnt/c/Users/Xiang/AppData/Local/Temp/opencode/run_host_tests_fast.sh /tmp/smartcaros_tests run all`
- ASan/UBSan: `EXTRA_CFLAGS='-g -O1 -fsanitize=address,undefined' bash ...`
- PowerShell: `powershell -ExecutionPolicy Bypass -File tools/build_host.ps1`, `check_syntax.ps1`, `check_standard.ps1`, `check_cortex_m_syntax.ps1`
