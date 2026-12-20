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
