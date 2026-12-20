# BSW 目标板 HAL 适配清单

> 本文件登记通信栈、网络管理栈、存储栈的 `*_Hal_*` 弱符号钩子与目标板接入要求。
> 主机测试保留弱符号默认实现；量产集成时由目标板在链接阶段提供强符号覆盖。

## 1. 通信栈

| 模块 | 弱符号钩子 | 默认主机行为 | 目标板职责 |
| --- | --- | --- | --- |
| Eth | `Eth_Hal_Transmit` / `Eth_Hal_Receive` / `Eth_Hal_GetLinkState` / `Eth_Hal_GetMacAddr` / `Eth_Hal_SetControllerMode` | 发送直接成功、接收无帧、链路可用 | 驱动 MAC/PHY、DMA 描述符、链路中断与时钟 |
| TcpIp | `TcpIp_Hal_Transmit` | 回环关闭时返回成功 | 将旧回环接口数据发往以太网接口（如需） |
| Can | Can 驱动 HAL（见 `Can.h`） | 主机模拟 | 目标 CAN 控制器收发、FD、错误帧与 Bus-Off |
| CanIf | 无独立 HAL，映射 `Can_*` | 主机模拟 | 配置 HOH/硬件对象与 TX 确认 |
| LinIf / Lin | Lin 驱动 HAL | 主机模拟 | LIN 收发器、调度表、休眠唤醒 |
| DoIP | 无独立 HAL，复用 SoAd/TcpIp | 主机/回环 | TCP 连接状态回调与 TLS 证书/PSK 配置加载 |

## 2. 网络管理栈

| 模块 | 弱符号钩子 | 目标板要求 |
| --- | --- | --- |
| CanNm | `CanNm_Hal_Transmit(uint8 channel, const uint8 *data, uint16 length)` | PduR/CanIf 路由失败时的直接 CAN 发送兜底 |
| UdpNm | `UdpNm_Hal_Transmit(uint8 channel, const uint8 *data, uint8 length)` | UDP 发送兜底 |
| LinNm | `LinNm_Hal_Transmit`（见 `LinNm.h`） | LIN NM 帧发送 |
| J1939Nm | `J1939Nm_Hal_Transmit`、`J1939Nm_Hal_TransmitFrame` | 紧凑帧发送与标准 29-bit CAN ID 帧发送 |
| OsekNM | `OsekNM_Hal_Transmit` | OSEK 环/直接 NM 帧发送 |
| J1939Rm | `J1939Rm_Hal_Transmit`（见 `J1939Rm.h`） | J1939 TP/发送队列接入 |
| Pnc | 无 HAL | 通过 ComM/CanNm/UdpNm 联动 |

通道映射约束：CanNm/OsekNM 默认只把通道 0/1 映射到 ComM 通道 0/1 与合法
PduR/CanIf PDU；通道 2/3 需显式调用 `CanNm_SetChannelMapping` /
`OsekNM_SetChannelMapping` 后才能驱动总线。

## 3. 存储栈

| 模块 | 弱符号钩子 | 目标板要求 |
| --- | --- | --- |
| Fls | `Fls_Hal_Read` / `Fls_Hal_Write` / `Fls_Hal_Erase` / `Fls_Hal_GetInfo` | Flash 扇区、异步忙状态、ECC/写保护、掉电恢复；`Fls_Hal_GetInfo` 报告介质几何与 ECC 计数 |
| Eep | `Eep_Hal_Read` / `Eep_Hal_Write` / `Eep_Hal_Erase` / `Eep_Hal_GetInfo` | EEPROM/仿真 EEPROM 字节读写、页写周期、写保护与 ECC 统计 |
| Vbl | `Vbl_Hal_Erase` / `Vbl_Hal_Write` / `Vbl_Hal_Read` | A/B 双 bank 物理映射、页对齐擦写、校验与启动回退；签名密钥由项目通过 `Vbl_SetSignatureKey` 注入 |

## 4. 验证建议

1. 主机测试：保留全部弱符号默认实现，运行全量用例与 ASan/UBSan。
2. 目标板 HIL：覆盖 CAN/LIN/Eth 收发、链路断开/恢复、休眠唤醒、令牌环、
   Flash/EEPROM 掉电中断恢复、Vbl A/B 回退与签名校验。
3. 标准线格式 J1939：标准模式下通过 `J1939Nm_Hal_TransmitFrame` 发送
   29-bit CAN ID + 8 字节帧，紧凑模式默认兼容旧测试。

## 5. 安全与加密栈

| 模块 | 弱符号钩子 | 默认主机行为 | 目标板职责 |
| --- | --- | --- | --- |
| Crypto | `Crypto_Hal_GetEntropy(uint8 *buf, uint32 length)` | 返回 FALSE，使用静态 xorshift64* | 接入硬件 TRNG/PRNG 熵源；返回 TRUE 时由 HAL 填充缓冲区 |
| KeyM | `KeyM_Hal_ReadBlock` / `KeyM_Hal_WriteBlock(uint16 blockId, uint8 *data, uint16 length)` | 静态模拟 NV（逻辑块 `0x40..0x4F`，每密钥两个 48 字节代次块） | 映射到 NvM/HSM/Fee 物理块；保证写失败/半写时旧代仍可读，长度必须为 `KEYM_NV_BLOCK_SIZE(48)` |
| Fvm | `Fvm_Hal_TriggerKeyUpdate(uint32 fvmId)` | 空实现（仅统计溢出） | 触发 KeyM 密钥更新流程并复位对应新鲜度计数器 |
| IdsM | `IdsM_Hal_Alarm(uint16 eventId)` | 空实现 | 告警灯/安全日志/OTA 安全事件上报 |

安全栈接口约定：

- KeyM 持久化使用 AES-ECB 包裹密钥 + CMAC 标签 + 32 位代次，`KEYM_KEY_LEN=16`；
  量产可将 `KeyM_Hal_*` 映射到 NvM 块并通过 `KeyM_GetKeyConfig` 核对访问掩码/一次性属性。
- SecOC 默认发送路由 PDU 10 → CanIf；`SecOC_SetPduConfig` 可配置新鲜度长度 1/2/4、
  MAC 长度 4/8/16、偏移与 `maxFreshGap`，Csm 服务 0 默认使用密钥 1。
- E2E Profile 05 通过 `CSM_SERVICE_SECOC_CMAC` 生成/校验 16 字节 CMAC，调用前需完成
  KeyM/Crypto/CryIf/Csm 初始化；Profile 01/02/03 无密钥依赖。
- IdsM 严重事件通过 `Dem_ReportErrorStatus(IDSM_DEM_EVENT_SECURITY_ATTACK)` 记录，
  并在 Dlt 已初始化时写入日志；可选 `IdsM_SetInhibitConfig` 触发 FiM 功能抑制。

## 6. 标定与监控栈

| 模块 | 弱符号钩子 | 默认主机行为 | 目标板职责 |
| --- | --- | --- | --- |
| Xcp | `Xcp_Hal_Transmit(PduIdType, const PduInfoType *)` | 直接返回 E_OK（不驱动总线） | 映射到 PduR/CanIf（CAN，<=8 字节）或 SoAd/UDP 5555（以太网，<=1500 字节）；回包走 CAN/Eth 回调 |
| Scm（OS 基线） | `Scm_Hal_GetTotalTicks` / `Scm_Hal_GetIdleTicks` / `Scm_Hal_GetIsrCount` / `Scm_Hal_GetTaskStackUsage` / `Scm_Hal_GetTaskStackSize` / `Scm_Hal_GetIsrStackUsageBytes` / `Scm_Hal_GetIsrStackSize` | 确定性模拟值 | 对接 OS 内核 tick/栈哨兵/中断与任务计数 |
| Scm（调度/时间） | `Scm_Hal_GetContextSwitchCount` / `Scm_Hal_GetReadyQueueMax` / `Scm_Hal_GetPreemptionCount` / `Scm_Hal_GetPriorityInversionCount` / `Scm_Hal_GetMaxScheduleLatencyUs` / `Scm_Hal_GetTimeUs` | 确定性模拟值/100us 递增 | 对接调度器钩子与高分辨率计时器；内核可直接调用 `Scm_GetTaskSwitchIn/Out` 等钩子 |
| Scm（持久化） | `Scm_Hal_NvRead` / `Scm_Hal_NvWrite(uint8 *, uint16)` | 静态模拟 NV 96 字节映像 | 映射到 NvM 块/Fee；长度固定 `SCM_NV_IMAGE_SIZE(96)` |

标定与监控接口约定：

- Xcp 内存区域 `0x10000000`（标定页 2x256）、`0x20000000`（PGM A/B 暂存区 2x256）为内建映射；
  `Xcp_RegisterMemoryRegion` 可注册其他只读/可写区域，只读区域写入返回 `XCP_ERR_WRITE_PROTECTED`。
- Xcp 传输层由 `Xcp_SetTransport` 选择；CONNECT 响应的 MAX_CTO/MAX_DTO 在 CAN 为 8，在以太网为 255。
- Scm 统计区基址 `SCM_XCP_BASE_ADDRESS(0x30000000)` 通过 `Scm_BindXcp` 注册为只读，EcuM 初始化时自动完成绑定；
  统计区布局为 `Scm_StatisticsType`，包含 CPU 千分比峰值、任务/ISR 次数与峰值、栈峰值和故障计数。
- Scm 阈值告警通过 Dlt 事件 `0x0501..0x0510` 与 Dem 事件 8..11 上报；告警仅在越过阈值/状态切换时触发，避免重复刷屏。

