/**
 * @file    Fvm.c
 * @brief   Fvm 实现：单调计数器 + NvM 持久化 + 滑动窗口抗重放。
 */

#include "Fvm.h"
#include "Det.h"

/* NvM 接口：本模块只依赖块读写与结果查询，按需本地声明，避免头文件环依赖。 */
extern Std_ReturnType NvM_ReadBlock(uint16 BlockId, void *NvM_DstPtr);
extern Std_ReturnType NvM_WriteBlock(uint16 BlockId, const void *NvM_SrcPtr);
extern Std_ReturnType NvM_GetErrorStatus(uint16 BlockId,
                                         uint8 *RequestResultPtr);

/* NvM 请求结果（与 NvM.h 的 NVM_REQ_* 对应，仅使用本模块关心的两项）。 */
#define FVM_NVM_REQ_OK          ((uint8)0U)
#define FVM_NVM_REQ_PENDING     ((uint8)2U)

/** @brief 每多少次主函数调用请求一次持久化。 */
#define FVM_PERSIST_CYCLES      ((uint8)100U)
/** @brief 擦除态计数器值，视为无效数据。 */
#define FVM_NV_INVALID_EPOCH    ((uint32)0xFFFFFFFFUL)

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
 * 内部状态
 *============================================================================*/
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Fvm_PduStateType Fvm_State[FVM_NUM_PDU];
static uint32 Fvm_NvEpoch;      /**< NvM 块 2 映像：全局新鲜度基准。 */
static boolean Fvm_Initialized;
static boolean Fvm_Dirty;
static boolean Fvm_RestorePending;
static boolean Fvm_WritePending;
static uint8 Fvm_PersistTimer;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/*==============================================================================
 * 内部函数
 *============================================================================*/
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  PDU 标识合法性检查。
 */
static boolean Fvm_IsValidPdu(uint16 pduId)
{
    return (pduId < FVM_NUM_PDU) ? TRUE : FALSE;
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
    }
}

/**
 * @brief  推进单个 PDU 的计数器与新鲜度值。
 */
static void Fvm_Advance(uint16 pduId)
{
    uint32 next = Fvm_State[pduId].counter + 1U;

    if (next == 0U) {
        /* 计数器回绕：保持非零，避免 0 被当作未初始化。 */
        next = 1U;
    }
    Fvm_State[pduId].counter = next;
    Fvm_State[pduId].value = next;
    Fvm_Dirty = TRUE;
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void Fvm_Init(void)
{
    uint16 i;

    for (i = 0U; i < FVM_NUM_PDU; ++i) {
        Fvm_State[i].value = 0U;
        Fvm_State[i].counter = 0U;
        Fvm_State[i].rxMax = 0U;
        Fvm_State[i].rxWindow = 0U;
        Fvm_State[i].rxInitialized = FALSE;
        Fvm_State[i].enabled = TRUE;
    }
    Fvm_NvEpoch = 0U;
    Fvm_Dirty = FALSE;
    Fvm_RestorePending = FALSE;
    Fvm_WritePending = FALSE;
    Fvm_PersistTimer = 0U;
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
    if (Fvm_PersistTimer >= FVM_PERSIST_CYCLES) {
        Fvm_PersistTimer = 0U;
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
        Fvm_Dirty = TRUE;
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

    Fvm_Advance(pduId);
    return E_OK;
}

Std_ReturnType Fvm_CheckFreshnessValue(uint16 pduId, uint32 value,
                                       Fvm_CheckResultType *result)
{
    Fvm_PduStateType *state;
    sint32 difference;

    if (result == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_CHECK_FRESHNESS,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Fvm_IsValidPdu(pduId) == FALSE) || (Fvm_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_FVM, FVM_API_CHECK_FRESHNESS,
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

    /* 首帧建立接收基线：对端起始值未知，接受并以此值同步窗口。 */
    if (state->rxInitialized == FALSE) {
        state->rxMax = value;
        state->rxWindow = 0U;
        state->rxInitialized = TRUE;
        *result = FVM_CHECK_FRESH;
        return E_OK;
    }

    /* 有符号差值可正确跨越 32 位回绕（窗口远小于 2^31）。 */
    difference = (sint32)(value - state->rxMax);

    if (difference > 0) {
        if ((uint32)difference >= FVM_WINDOW_SIZE) {
            state->rxWindow = 0U;
        } else {
            state->rxWindow <<= (uint32)difference;
        }
        state->rxWindow |= 1UL;
        state->rxMax = value;
        *result = FVM_CHECK_FRESH;
        return E_OK;
    }

    if (difference == 0) {
        *result = FVM_CHECK_REPEATED;
        return E_NOT_OK;
    }

    {
        uint32 distance = (uint32)(-difference);

        if (distance >= FVM_WINDOW_SIZE) {
            *result = FVM_CHECK_TOO_OLD;
            return E_NOT_OK;
        }
        if ((state->rxWindow & (1UL << (distance - 1U))) != 0UL) {
            *result = FVM_CHECK_REPEATED;
            return E_NOT_OK;
        }
        state->rxWindow |= (1UL << (distance - 1U));
        *result = FVM_CHECK_FRESH;
        return E_OK;
    }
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
