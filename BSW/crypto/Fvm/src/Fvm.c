/**
 * @file    Fvm.c
 * @brief   Fvm 实现：单调计数器 + NvM 持久化 + 滑动窗口抗重放 + 溢出触发。
 */

#include "Fvm.h"
#include "Det.h"
#include "SchM.h"

/* NvM 接口：本模块只依赖块读写与结果查询，按需本地声明，避免头文件环依赖。 */
extern Std_ReturnType NvM_ReadBlock(uint16 BlockId, void *NvM_DstPtr);
extern Std_ReturnType NvM_WriteBlock(uint16 BlockId, const void *NvM_SrcPtr);
extern Std_ReturnType NvM_GetErrorStatus(uint16 BlockId,
                                         uint8 *RequestResultPtr);

/* NvM 请求结果（与 NvM.h 的 NVM_REQ_* 对应，仅使用本模块关心的两项）。 */
#define FVM_NVM_REQ_OK          ((uint8)0U)
#define FVM_NVM_REQ_PENDING     ((uint8)2U)

/** @brief 默认每多少次主函数调用请求一次持久化。 */
#define FVM_PERSIST_CYCLES      ((uint8)100U)
/** @brief 擦除态计数器值，视为无效数据。 */
#define FVM_NV_INVALID_EPOCH    ((uint32)0xFFFFFFFFUL)
/** @brief 默认最大前向差值（无限制）。 */
#define FVM_NO_GAP_LIMIT        ((uint32)0xFFFFFFFFUL)

/*==============================================================================
 * 内部类型
 *============================================================================*/

/** @brief 单个 PDU 的新鲜度状态。 */
typedef struct Fvm_PduStateType_tag {
    uint32  value;      /**< 当前新鲜度值（发送侧）。 */
    uint32  counter;    /**< 单调计数器。 */
    uint32  rxMax;      /**< 已接受的最大接收值。 */
    uint32  rxWindow;   /**< 抗重放位图：bit n 表示 rxMax-(n+1) 已收到。 */
    boolean rxInitialized; /**< 接收窗口是否已建立基线。 */
    boolean enabled;    /**< 该 PDU 是否启用。 */
} Fvm_PduStateType;

/*==============================================================================
 * 默认配置
 *============================================================================*/
#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

static const Fvm_ConfigType Fvm_DefaultConfig[FVM_NUM_PDU] = {
    { 0U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 1U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 2U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 3U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 4U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 5U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 6U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 7U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 8U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 9U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 10U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 11U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 12U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 13U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 14U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES },
    { 15U, 4U, 0UL, FVM_NV_INVALID_EPOCH, FVM_NVM_BLOCK_ID, FVM_PERSIST_CYCLES }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Fvm_PduStateType Fvm_State[FVM_NUM_PDU];
static Fvm_ConfigType Fvm_ConfigTable[FVM_NUM_PDU];
static Fvm_StatisticsType Fvm_Stats;
static uint32 Fvm_NvEpoch;      /**< NvM 块 2 映像：全局新鲜度基准。 */
static boolean Fvm_Initialized;
static boolean Fvm_Dirty;
static boolean Fvm_RestorePending;
static boolean Fvm_WritePending;
static uint8 Fvm_PersistTimer;
static uint8 Fvm_PersistThreshold;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define FVM_WEAK    __attribute__((weak))
#else
#define FVM_WEAK
#endif

FVM_WEAK void Fvm_Hal_TriggerKeyUpdate(uint32 fvmId)
{
    (void)fvmId;
}

/**
 * @brief  PDU 标识合法性检查。
 */
static boolean Fvm_IsValidPdu(uint16 pduId)
{
    return (pduId < FVM_NUM_PDU) ? TRUE : FALSE;
}

/**
 * @brief  按配置长度计算计数器掩码。
 */
static uint32 Fvm_LengthMask(uint8 len)
{
    if (len == 1U) {
        return 0xFFUL;
    }
    if (len == 2U) {
        return 0xFFFFUL;
    }
    return 0xFFFFFFFFUL;
}

/**
 * @brief  标记脏数据并采用最小持久化阈值。
 */
static void Fvm_MarkDirty(uint16 pduId)
{
    Fvm_Dirty = TRUE;
    if (Fvm_ConfigTable[pduId].persistStep < Fvm_PersistThreshold) {
        Fvm_PersistThreshold = Fvm_ConfigTable[pduId].persistStep;
    }
}

/**
 * @brief  计算全局新鲜度基准：所有 PDU 计数器的最大值。
 */
static uint32 Fvm_ComputeEpoch(void)
{
    uint16 i;
    uint32 epoch = Fvm_NvEpoch;

    for (i = 0U; i < FVM_NUM_PDU; ++i) {
        if (Fvm_State[i].counter > epoch) {
            epoch = Fvm_State[i].counter;
        }
    }
    return epoch;
}

/**
 * @brief  应用持久化基准：所有 PDU 从该值继续，保证重启后单调不回退。
 */
static void Fvm_ApplyEpoch(uint32 epoch)
{
    uint16 i;

    if ((epoch == 0U) || (epoch == FVM_NV_INVALID_EPOCH)) {
        /* 无有效持久化数据（首次上电或擦除态），保持冷启动状态。 */
        return;
    }

    for (i = 0U; i < FVM_NUM_PDU; ++i) {
        if (Fvm_State[i].counter < epoch) {
            Fvm_State[i].counter = epoch;
            Fvm_State[i].value = epoch;
        }
        Fvm_State[i].rxMax = epoch;
        Fvm_State[i].rxWindow = 0U;
        Fvm_State[i].rxInitialized = TRUE;
    }
    ++Fvm_Stats.Restores;
}

/**
 * @brief  把当前全局基准提交给 NvM（异步写，源缓冲保持有效）。
 */
static void Fvm_Persist(void)
{
    Fvm_NvEpoch = Fvm_ComputeEpoch();
    if (NvM_WriteBlock(FVM_NVM_BLOCK_ID, &Fvm_NvEpoch) == E_OK) {
        Fvm_Dirty = FALSE;
        Fvm_WritePending = TRUE;
        ++Fvm_Stats.Persists;
    }
}

/**
 * @brief  执行溢出处理：统计、触发密钥更新、计数器复位到初值。
 */
static void Fvm_HandleOverflow(uint16 pduId)
{
    const Fvm_ConfigType *pCfg = &Fvm_ConfigTable[pduId];
    uint32 resetValue = pCfg->initValue & Fvm_LengthMask(pCfg->len);

    ++Fvm_Stats.Overflows;
    Fvm_Hal_TriggerKeyUpdate((uint32)pduId);
    Fvm_State[pduId].counter = resetValue;
    Fvm_State[pduId].value = resetValue;
    Fvm_MarkDirty(pduId);
}

/**
 * @brief  推进单个 PDU 的计数器与新鲜度值。
 */
static void Fvm_Advance(uint16 pduId)
{
    const Fvm_ConfigType *pCfg = &Fvm_ConfigTable[pduId];
    uint32 mask = Fvm_LengthMask(pCfg->len);
    uint32 next = (Fvm_State[pduId].counter + 1UL) & mask;

    ++Fvm_Stats.Increments;
    if (next == 0UL) {
        /* 长度掩码回绕（1/2 字节或 4 字节 32 位回绕）。 */
        Fvm_HandleOverflow(pduId);
        return;
    }
    Fvm_State[pduId].counter = next;
    Fvm_State[pduId].value = next;
    Fvm_MarkDirty(pduId);

    if ((pCfg->overflowThr != 0UL) &&
        (Fvm_State[pduId].counter >= pCfg->overflowThr)) {
        Fvm_HandleOverflow(pduId);
    }
}

/**
 * @brief  带 gap 参数的抗重放核心实现。
 */
static Std_ReturnType Fvm_CheckCore(uint16 pduId, uint32 value,
                                    uint32 maxGap, Fvm_CheckResultType *result,
                                    uint8 apiId)
{
    Fvm_PduStateType *state;
    sint32 difference;

    if (result == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, apiId, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Fvm_IsValidPdu(pduId) == FALSE) || (Fvm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, apiId,
                       (Fvm_IsValidPdu(pduId) == FALSE) ? BSW_E_PARAM_ID
                                                        : BSW_E_PARAM_UNINIT);
        *result = FVM_CHECK_DISABLED;
        return E_NOT_OK;
    }

    state = &Fvm_State[pduId];
    if (state->enabled == FALSE) {
        *result = FVM_CHECK_DISABLED;
        return E_NOT_OK;
    }
    ++Fvm_Stats.Checks;

    SchM_Enter_Exclusive(0U);
    /* 首帧建立接收基线：对端起始值未知，接受并以此值同步窗口。 */
    if (state->rxInitialized == FALSE) {
        state->rxMax = value;
        state->rxWindow = 0U;
        state->rxInitialized = TRUE;
        *result = FVM_CHECK_FRESH;
        ++Fvm_Stats.Fresh;
        SchM_Exit_Exclusive(0U);
        return E_OK;
    }

    /* 有符号差值可正确跨越 32 位回绕（窗口远小于 2^31）。 */
    difference = (sint32)(value - state->rxMax);

    if (difference > 0) {
        if ((uint32)difference > maxGap) {
            *result = FVM_CHECK_OUT_OF_GAP;
            ++Fvm_Stats.OutOfGap;
            SchM_Exit_Exclusive(0U);
            return E_NOT_OK;
        }
        if ((uint32)difference >= FVM_WINDOW_SIZE) {
            state->rxWindow = 0U;
        } else {
            state->rxWindow <<= (uint32)difference;
        }
        state->rxWindow |= 1UL;
        state->rxMax = value;
        *result = FVM_CHECK_FRESH;
        ++Fvm_Stats.Fresh;
        SchM_Exit_Exclusive(0U);
        return E_OK;
    }

    if (difference == 0) {
        *result = FVM_CHECK_REPEATED;
        ++Fvm_Stats.Repeated;
        SchM_Exit_Exclusive(0U);
        return E_NOT_OK;
    }

    {
        uint32 distance = (uint32)(-difference);

        if (distance >= FVM_WINDOW_SIZE) {
            *result = FVM_CHECK_TOO_OLD;
            ++Fvm_Stats.TooOld;
            SchM_Exit_Exclusive(0U);
            return E_NOT_OK;
        }
        if ((state->rxWindow & (1UL << (distance - 1U))) != 0UL) {
            *result = FVM_CHECK_REPEATED;
            ++Fvm_Stats.Repeated;
            SchM_Exit_Exclusive(0U);
            return E_NOT_OK;
        }
        state->rxWindow |= (1UL << (distance - 1U));
        *result = FVM_CHECK_FRESH;
        ++Fvm_Stats.Fresh;
        SchM_Exit_Exclusive(0U);
        return E_OK;
    }
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void Fvm_Init(void)
{
    uint16 i;

    for (i = 0U; i < (uint16)FVM_NUM_PDU; ++i) {
        Fvm_ConfigTable[i] = Fvm_DefaultConfig[i];
        Fvm_State[i].value = 0U;
        Fvm_State[i].counter = 0U;
        Fvm_State[i].rxMax = 0U;
        Fvm_State[i].rxWindow = 0U;
        Fvm_State[i].rxInitialized = FALSE;
        Fvm_State[i].enabled = TRUE;
    }
    for (i = 0U; i < (uint16)sizeof(Fvm_Stats); ++i) {
        ((uint8 *)&Fvm_Stats)[i] = 0U;
    }
    Fvm_NvEpoch = 0U;
    Fvm_Dirty = FALSE;
    Fvm_RestorePending = FALSE;
    Fvm_WritePending = FALSE;
    Fvm_PersistTimer = 0U;
    Fvm_PersistThreshold = (uint8)FVM_PERSIST_CYCLES;
    Fvm_Initialized = TRUE;

    /* 异步读：结果由 Fvm_MainFunction 轮询后应用。 */
    if (NvM_ReadBlock(FVM_NVM_BLOCK_ID, &Fvm_NvEpoch) == E_OK) {
        Fvm_RestorePending = TRUE;
    }
}

void Fvm_MainFunction(void)
{
    uint8 result = 0U;

    if (Fvm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_MAIN_FUNCTION,
                       BSW_E_PARAM_UNINIT);
        return;
    }

    if (Fvm_RestorePending == TRUE) {
        if ((NvM_GetErrorStatus(FVM_NVM_BLOCK_ID, &result) == E_OK) &&
            (result != FVM_NVM_REQ_PENDING)) {
            if (result == FVM_NVM_REQ_OK) {
                Fvm_ApplyEpoch(Fvm_NvEpoch);
            }
            Fvm_RestorePending = FALSE;
        }
        return;
    }

    if (Fvm_WritePending == TRUE) {
        if ((NvM_GetErrorStatus(FVM_NVM_BLOCK_ID, &result) == E_OK) &&
            (result != FVM_NVM_REQ_PENDING)) {
            Fvm_WritePending = FALSE;
        }
        return;
    }

    if (Fvm_Dirty == FALSE) {
        return;
    }

    ++Fvm_PersistTimer;
    if (Fvm_PersistTimer >= Fvm_PersistThreshold) {
        Fvm_PersistTimer = 0U;
        Fvm_PersistThreshold = (uint8)FVM_PERSIST_CYCLES;
        Fvm_Persist();
    }
}

Std_ReturnType Fvm_GetFreshnessValue(uint16 pduId, uint32 *value)
{
    if (value == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_FRESHNESS,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Fvm_IsValidPdu(pduId) == FALSE) || (Fvm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_FRESHNESS,
                       (Fvm_IsValidPdu(pduId) == FALSE) ? BSW_E_PARAM_ID
                                                        : BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    *value = Fvm_State[pduId].value;
    return E_OK;
}

Std_ReturnType Fvm_SetFreshnessValue(uint16 pduId, uint32 value)
{
    if ((Fvm_IsValidPdu(pduId) == FALSE) || (Fvm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_SET_FRESHNESS,
                       (Fvm_IsValidPdu(pduId) == FALSE) ? BSW_E_PARAM_ID
                                                        : BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    Fvm_State[pduId].value = value;
    if (value > Fvm_State[pduId].counter) {
        Fvm_State[pduId].counter = value;
        Fvm_MarkDirty(pduId);
    }
    return E_OK;
}

Std_ReturnType Fvm_GetFreshnessCounter(uint16 pduId, uint32 *counter)
{
    if (counter == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_COUNTER,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Fvm_IsValidPdu(pduId) == FALSE) || (Fvm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_COUNTER,
                       (Fvm_IsValidPdu(pduId) == FALSE) ? BSW_E_PARAM_ID
                                                        : BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    *counter = Fvm_State[pduId].counter;
    return E_OK;
}

Std_ReturnType Fvm_SyncFreshnessValue(uint16 pduId)
{
    if ((Fvm_IsValidPdu(pduId) == FALSE) || (Fvm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_SYNC_FRESHNESS,
                       (Fvm_IsValidPdu(pduId) == FALSE) ? BSW_E_PARAM_ID
                                                        : BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    SchM_Enter_Exclusive(0U);
    Fvm_Advance(pduId);
    SchM_Exit_Exclusive(0U);
    return E_OK;
}

Std_ReturnType Fvm_CheckFreshnessValue(uint16 pduId, uint32 value,
                                       Fvm_CheckResultType *result)
{
    return Fvm_CheckCore(pduId, value, FVM_NO_GAP_LIMIT, result,
                         FVM_API_CHECK_FRESHNESS);
}

Std_ReturnType Fvm_CheckFreshnessValueEx(uint16 pduId, uint32 value,
                                         uint32 maxGap,
                                         Fvm_CheckResultType *result)
{
    return Fvm_CheckCore(pduId, value, maxGap, result,
                         FVM_API_CHECK_FRESHNESS);
}

Std_ReturnType Fvm_GetAndIncrement(uint32 fvmId, uint32 *pValue)
{
    if (pValue == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_AND_INCREMENT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((fvmId >= (uint32)FVM_NUM_PDU) || (Fvm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_AND_INCREMENT,
                       (fvmId >= (uint32)FVM_NUM_PDU) ? BSW_E_PARAM_ID
                                                      : BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    SchM_Enter_Exclusive(0U);
    *pValue = Fvm_State[fvmId].value;
    Fvm_Advance((uint16)fvmId);
    SchM_Exit_Exclusive(0U);
    return E_OK;
}

uint32 Fvm_GetLocalValue(uint32 fvmId)
{
    if ((fvmId >= (uint32)FVM_NUM_PDU) || (Fvm_Initialized == FALSE)) {
        return 0UL;
    }
    if (Fvm_State[fvmId].rxInitialized == FALSE) {
        return 0UL;
    }
    return Fvm_State[fvmId].rxMax;
}

void Fvm_UpdateLocalValue(uint32 fvmId, uint32 newValue)
{
    Fvm_PduStateType *state;
    sint32 difference;

    if ((fvmId >= (uint32)FVM_NUM_PDU) || (Fvm_Initialized == FALSE)) {
        return;
    }
    state = &Fvm_State[fvmId];
    SchM_Enter_Exclusive(0U);
    if (state->rxInitialized == FALSE) {
        state->rxMax = newValue;
        state->rxWindow = 0U;
        state->rxInitialized = TRUE;
    } else {
        difference = (sint32)(newValue - state->rxMax);
        if (difference > 0) {
            if ((uint32)difference >= FVM_WINDOW_SIZE) {
                state->rxWindow = 0U;
            } else {
                state->rxWindow <<= (uint32)difference;
            }
            state->rxWindow |= 1UL;
            state->rxMax = newValue;
        }
    }
    SchM_Exit_Exclusive(0U);
}

boolean Fvm_CheckFreshness(uint32 fvmId, uint32 rxValue)
{
    Fvm_CheckResultType result = FVM_CHECK_DISABLED;
    Std_ReturnType ret;

    if (fvmId >= (uint32)FVM_NUM_PDU) {
        return FALSE;
    }
    ret = Fvm_CheckFreshnessValue((uint16)fvmId, rxValue, &result);
    return ((ret == E_OK) && (result == FVM_CHECK_FRESH)) ? TRUE : FALSE;
}

void Fvm_SyncValue(uint32 fvmId, uint32 syncValue)
{
    if ((fvmId >= (uint32)FVM_NUM_PDU) || (Fvm_Initialized == FALSE)) {
        return;
    }
    SchM_Enter_Exclusive(0U);
    Fvm_State[fvmId].value = syncValue;
    if (syncValue > Fvm_State[fvmId].counter) {
        Fvm_State[fvmId].counter = syncValue;
        Fvm_MarkDirty((uint16)fvmId);
    }
    SchM_Exit_Exclusive(0U);
}

Std_ReturnType Fvm_SetConfig(uint32 fvmId, const Fvm_ConfigType *pConfig)
{
    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_SET_CONFIG,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((fvmId >= (uint32)FVM_NUM_PDU) || (Fvm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_SET_CONFIG,
                       (fvmId >= (uint32)FVM_NUM_PDU) ? BSW_E_PARAM_ID
                                                      : BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((pConfig->len != 1U) && (pConfig->len != 2U) &&
        (pConfig->len != 4U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_SET_CONFIG,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (pConfig->persistStep == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_SET_CONFIG,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    Fvm_ConfigTable[fvmId] = *pConfig;
    Fvm_ConfigTable[fvmId].fvmId = fvmId;
    return E_OK;
}

Std_ReturnType Fvm_GetConfig(uint32 fvmId, Fvm_ConfigType *pConfig)
{
    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_CONFIG,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((fvmId >= (uint32)FVM_NUM_PDU) || (Fvm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_CONFIG,
                       (fvmId >= (uint32)FVM_NUM_PDU) ? BSW_E_PARAM_ID
                                                      : BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pConfig = Fvm_ConfigTable[fvmId];
    return E_OK;
}

Std_ReturnType Fvm_GetStatistics(Fvm_StatisticsType *pStatistics)
{
    if (pStatistics == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_STATISTICS,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *pStatistics = Fvm_Stats;
    return E_OK;
}

void Fvm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }

    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_FVM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
