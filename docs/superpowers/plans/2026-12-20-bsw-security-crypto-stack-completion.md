# BSW 安全与加密栈完整实现计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 按《BSW 安全与加密栈完整实现规范（AUTOSAR CP 对齐）》补全 SmartCarOs 安全与加密栈：Crypto/CryIf/Csm/KeyM/SecOC/Fvm/IdsM/E2E，并保持既有公开 API、主机自检与全量测试语义兼容。

**Architecture:** 保持 BSW 静态分配、`Lib_MemMap.h` 分节、`BSW_DET_REPORT` 校验；Crypto 提供可切换算法原语（AES-CTR/ECB/CBC、CMAC、HMAC-SHA256、SHA-256、CRC32、随机数），KeyM 以加密分块与两代原子更新管理密钥，CryIf 按 Job/KeyMap 路由到驱动并支持异步队列，Csm 在 Job 接口之上提供 Service 配置层；Fvm 维护新鲜度计数器与滑动窗口，SecOC 按 PDU 配置封装/校验，IdsM 做事件聚合、规则监控与 Dem/Dlt/FiM 联动，E2E 支持 Profile 01/02/03/05 与状态机。

**Tech Stack:** C99、`Std_Types`/`ComStack_Types`/`Bsw_Config.h`、`LIB` 分节、主机 WSL gcc 与 `tests/host` 测试框架。

**Spec:** `D:\01 Learning\Erika3\BSW 安全与加密栈完整实现规范（AUTOSAR CP 对齐）.md`

## Global Constraints

- UTF-8 无 BOM、LF、4 空格、行宽 <= 120、文件末尾单换行。
- 所有密钥槽、Job 队列、计数器、缓冲区、配置表静态分配，禁止动态内存。
- 代码/常量/运行态变量使用 `LIB_START_SEC_*` / `LIB_STOP_SEC_*` 与 `Lib_MemMap.h` 分节。
- API 入口做参数/未初始化校验，统一 `BSW_DET_REPORT`；保留既有公开 API 与测试语义。
- 密钥明文仅存在于 RAM 密钥槽；临时密钥缓冲使用后清零；禁止导出接口以外的明文持久化。
- 新能力通过显式 API/配置启用，不改变既有默认行为与既有测试结果。

## Review Focus

- KeyM 的访问掩码/一次性写入/两代原子更新/派生/安全擦除与临时缓冲清零。
- CryIf 多驱动路由、异步队列状态与 MainFunction 推进、密钥映射校验。
- Csm Service 权限拒绝、MAC 截断、CRC/HMAC/CBC 算法分派。
- SecOC 1/2/4 字节新鲜度、4/8/16 字节 MAC、maxFreshGap、重放/篡改拒绝与事件计数。
- Fvm 计数递增/窗口/溢出触发密钥更新钩子/掉电恢复；IdsM 规则检测与 Dem/Dlt/FiM 联动；E2E 03/05 与状态机丢失计数。

---

### Task 1: Crypto 驱动扩展（算法原语与随机数）

**Files:**
- Modify: `BSW/crypto/Crypto/api/Crypto.h`、`BSW/crypto/Crypto/src/Crypto.c`
- Modify: `BSW/Common/api/Bsw_Config.h`

**Interfaces:**
- 保留现有 `Crypto_*` 全部签名与默认 CTR/CMAC/SHA-256 行为。
- 新增算法常量（`CRYPTO_ALG_AES_128_CTR/ECB/CBC`、`CRYPTO_ALG_AES_CMAC_128`、`CRYPTO_ALG_HMAC_SHA256`、`CRYPTO_ALG_SHA256`、`CRYPTO_ALG_CRC32`、`CRYPTO_ALG_ANY`）。
- 新增：`Crypto_MacGenerateAlg/Crypto_MacVerifyAlg/Crypto_EncryptAlg/Crypto_DecryptAlg`（按 algId 分派）、`Crypto_AesEcbEncrypt/Decrypt`、`Crypto_AesCbcEncrypt/Decrypt`、`Crypto_HmacSha256`、`Crypto_Crc32`、`Crypto_RandomGenerate`、`Crypto_AesEcbEncryptBlockRaw/Crypto_AesCmacRaw`（KeyM 封装用）。

- [x] 实现 AES-128 解密（InvSbox/InvShiftRows/InvMixColumns）与 ECB/CBC 分组模式，校验长度 16 倍数。
- [x] 实现 HMAC-SHA256、CRC-32/ISO-HDLC、静态 xorshift64* 随机数生成与 ALG 分派；常时间 MAC 比较。
- [x] 在 `test_crypto_stack.c` 以 FIPS-197/RFC 4493/RFC 4231/CRC 标准向量验证并测试 KeyM raw 原语。

### Task 2: CryIf 驱动表/密钥映射/异步队列

**Files:**
- Modify: `BSW/crypto/CryIf/api/CryIf.h`、`BSW/crypto/CryIf/src/CryIf.c`

**Interfaces:**
- 保留现有同步 API 与状态语义。
- 新增 `CryIf_AlgIdType`、`CryIf_DrvFuncType`、`CryIf_KeyMapType`、`CryIf_RegisterDriver(uint8, const CryIf_DrvFuncType *)`、`CryIf_SetKeyRoute(keyId, drvIdx, drvKeySlot, algId)`。
- 新增 `CryIf_MacGenerateAlg/CryIf_MacVerifyAlg/CryIf_EncryptAlg/CryIf_DecryptAlg`、`CryIf_HashCalculate`、`CryIf_Crc32`、`CryIf_RandomGenerate`。
- 新增异步：`CryIf_AsyncMacGenerate/AsyncMacVerify/AsyncEncrypt/AsyncDecrypt/AsyncHash`、`CryIf_GetJobResult`、`CryIf_MainFunction`。

- [x] 静态驱动表默认绑定 Crypto 驱动 0；驱动 1 为空槽可注册；密钥表 0..7 默认路由驱动 0。
- [x] Job 配置算法类别与 KeyMap algId 兼容性校验；未知 KeyId/驱动/算法上报 Det 返回 E_NOT_OK。
- [x] 静态异步作业队列（深度 8），Busy 时拒绝同 Job 新请求，MainFunction 每次推进一条并更新 OK/FAILED。

### Task 3: Csm Service 配置层

**Files:**
- Modify: `BSW/crypto/Csm/api/Csm.h`、`BSW/crypto/Csm/src/Csm.c`

**Interfaces:**
- 保留现有 Job API 及队列语义。
- 新增 `Csm_ServiceIdType` 常量（SECOC_CMAC/E2E_CRC/OTA_AES_CBC/DIAG_SECURITY 等）、`Csm_ServiceConfigType`、静态服务配置表。
- 新增 `Csm_GenerateMac/Csm_VerifyMac/Csm_EncryptData/Csm_DecryptData/Csm_CalculateHash/Csm_SecOcGenerateMac/Csm_Crc32`。

- [x] 服务 ID/accessAllowed 校验失败报 Det；参数指针校验；统计服务调用/拒绝次数（可选查询）。
- [x] Service API 按配置的 jobId/keyId/algId 调 CryIf Alg 接口并维护 Job 状态；CRC32 服务输出 4 字节大端，SHA256 输出 32 字节。
- [x] 测试 Access denied、cmac/crc/cbc/hash 服务结果与旧 Job API 回归。

### Task 4: KeyM 生命周期管理

**Files:**
- Modify: `BSW/crypto/KeyM/api/KeyM.h`、`BSW/crypto/KeyM/src/KeyM.c`

**Interfaces:**
- 保留 `KeyM_Init/GetKey/SetKey/UpdateKey/GetKeyStatus/GetVersionInfo` 行为。
- 新增 `KeyM_KeyConfigType` 表（类型/长度/accessMask/nvmBlockId/ramSlotIdx/writeOnce）、`KeyM_GetKeyConfig`、`KeyM_LoadKey(keyId, requesterServiceId)`、`KeyM_UnloadKey`、`KeyM_ReplaceKey(keyId,newKey,len)`（原子两代更新）、`KeyM_DeriveKey(rootId,derivedId,seed,seedLen)`、`KeyM_EraseKey`、`KeyM_MainFunction`、`KeyM_FormatStorage`、`KeyM_GetStatistics`、弱 HAL `KeyM_Hal_ReadBlock/WriteBlock`。

- [x] 密钥槽加密持久化：AES-ECB(wrapKey) + CMAC 标签 + 代次/魔数, 双 block 取最高有效代次；SetKey/Replace 写非活动块并回读验证，模拟掉电保留旧代。
- [x] 访问控制（accessMask 位）、writeOnce 拒绝二次改写、LoadKey 从存储解密、Unload/Erase 清零与随机覆盖、Derive=CMAC(root,seed) 写入派生槽。
- [x] 临时缓冲清零；测试权限拒绝、持久化恢复、原子更新/回读失败回退、派生向量、擦除不可恢复。

### Task 5: Fvm 新鲜度增强

**Files:**
- Modify: `BSW/crypto/Fvm/api/Fvm.h`、`BSW/crypto/Fvm/src/Fvm.c`

**Interfaces:**
- 保留既有 API 与 NvM block 2 全局基准/100 周期持久化行为。
- 新增 `Fvm_ConfigType` 表与 `Fvm_SetConfig`、`Fvm_GetAndIncrement`、`Fvm_GetLocalValue`、`Fvm_UpdateLocalValue`、`Fvm_CheckFreshness`、`Fvm_SyncValue`、弱 `Fvm_Hal_TriggerKeyUpdate`、`Fvm_GetStatistics`。

- [x] 递增原子（SchM 互斥区）、长度掩码 1/2/4、溢出阈值触发弱钩子与计数复位。
- [x] 滑动窗口检查保留 32 宽窗口；maxGap 校验辅助供 SecOC 使用（`Fvm_CheckFreshnessValueEx`）。
- [x] 测试递增/窗口/重复/过旧/溢出钩子/掉电恢复与统计。

### Task 6: SecOC 可配置保护

**Files:**
- Modify: `BSW/crypto/SecOC/api/SecOC.h`、`BSW/crypto/SecOC/src/SecOC.c`

**Interfaces:**
- 保留 `SecOC_Transmit/RxIndication/VerifyStatus/GetAuthFailureCount/GetReplayCount` 行为与默认 4+4 尾部布局。
- 新增 `SecOC_PduConfigType` 默认表、`SecOC_SetPduConfig/GetPduConfig`、可配置 freshLen(1/2/4)、macLen(4/8/16)、freshOffset/macOffset、maxFreshGap、macServiceId、tx/rx enable、方向统计。

- [x] 发送：Fvm_GetAndIncrement 取新鲜度，按长度写大端，Csm_SecOcGenerateMac 计算截断 MAC，PduR 转发失败上报事件；成功则保留计数器已递增语义。
- [x] 接收：长度/配置校验、MAC 常时间比较、新鲜度窗口+maxGap 校验、失败分别计数与 IdsM 上报、剥离尾部上送 Com；校验状态老化保留。
- [x] 测试 1/2/4 与 4/8/16 组合、篡改/重放/超窗口/超 gap/配置错误以及既有回环流程。

### Task 7: IdsM 规则检测与 Dem/Dlt/FiM 联动

**Files:**
- Modify: `BSW/crypto/IdsM/api/IdsM.h`、`BSW/crypto/IdsM/src/IdsM.c`

**Interfaces:**
- 保留事件缓冲/聚合/严重度/告警钩子/GetEvent API。
- 新增事件常量（MAC_FAIL/REPLAY_ATTACK/ABNORMAL_RATE/ILLEGAL_ID/ILLEGAL_DIAG/BUS_SILENT）、`IdsM_ReportEventEx(eventId,severity,param)`、`IdsM_GetEventEx`、`IdsM_ConfigureMonitor`、`IdsM_MonitorPdu(pduId,isTx)`、`IdsM_MonitorDiag(authorized)`、`IdsM_SetInhibitConfig`、`IdsM_GetStatistics`、`IdsM_GetAggregate`。

- [x] 严重事件报警钩子 + Dem_ReportErrorStatus + 可选 Dlt 日志 + 可配置 FiM 功能抑制；事件参数记录。
- [x] PDU 监控：非法 ID、速率超限、总线静默；诊断未授权事件；统计计数。
- [x] 测试规则触发/事件参数/严重事件 Dem+Dlt+FiM 联动/速率窗口恢复。

### Task 8: E2E Profile 03/05 与状态机

**Files:**
- Modify: `BSW/crypto/E2E/api/E2E.h`、`BSW/crypto/E2E/src/E2E.c`

**Interfaces:**
- 保留现有 `E2E_Protect/E2E_Check` Profile 01/02 行为与状态码。
- 新增 Profile 03(32-bit counter+CRC32)、Profile 05(16-bit counter+CMAC16 via Csm service 0)；`E2E_ConfigType` 配置表（maxLostCnt/profile/keyId/长度）、`E2E_SetConfig`、`E2E_ProtectEx/CheckEx`（uint32 计数器）、状态化 `E2E_ProtectState/CheckState`、`E2E_GetOkState/GetLostCount`。

- [x] 通用 CRC/计数器模运算与长度上限校验；P05 使用 Csm_GenerateMac，MAC 区域参与时按零填充。
- [x] 状态机按 maxLostCnt 判定 OK/REPEATED/LOST/ERROR，更新 okState/lostCnt/rxCounter；旧 API 包装兼容。
- [x] 测试 Profile 03 CRC32/Profile 05 CMAC 回环与篡改、丢失计数、重复/错误状态、跨配置状态隔离。

### Task 9: 集成、文档与验收

**Files:**
- Modify: `BSW/Common/src/SchM.c`（调度 KeyM/CryIf MainFunction）、`tests/host/test_main.c`、`tests/host/crypto_selftest_stubs.c/.h`、`tests/host/test_crypto_stack.c`
- Modify: `README.md`、`doc/SmartCarOs-Module-Matrix.md`、`doc/SmartCarOs-Architecture.md`、`doc/porting-bsw-hal.md`、`doc/SmartCarOs-Rebuild-Plan.md`

- [x] 运行全量主机测试 + ASan/UBSan + `check_syntax.ps1` + `check_standard.ps1` + `check_cortex_m_syntax.ps1` + `build_host.ps1`。
- [x] 更新文档验收记录与 HAL 弱符号清单，登记本计划全部勾选。

## Completion Record

- 主机全量（WSL gcc）：78 tests, 0 failure；ASan/UBSan 同结果。
- 独立密码栈自检：`tests/host/crypto_selftest.c` ALL TESTS PASSED（含 NIST/FIPS/RFC 向量、Fvm 桩持久化、SecOC 回环）。
- `tools/check_syntax.ps1`：83 文件 0 失败；`tools/check_standard.ps1`：423 文件 0 违规；`tools/check_cortex_m_syntax.ps1`：98 文件 0 失败；`tools/build_host.ps1`：87 源文件链接成功。
- 新增测试：`tests/host/test_crypto_stack.c` 8 项用例，注册到 `test_main.c::run_crypto_stack_tests`。
