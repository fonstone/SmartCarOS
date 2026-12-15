/**
 * @file    EthTSyn.c
 * @brief   EthTSyn 实现：80 位时间戳解析 + 偏移维护 + StbM 更新。
 */

#include "EthTSyn.h"
#include "EthIf.h"
#include "Det.h"

#ifndef ETHTSYN_NS_PER_SECOND
#define ETHTSYN_NS_PER_SECOND       ((uint32)1000000000UL)
#endif

/** @brief 同步报文类型。 */
#define ETHTSYN_TYPE_SYNC           ((uint8)0x00U)
#define ETHTSYN_TYPE_FOLLOW_UP      ((uint8)0x02U)
/** @brief gPTP 以太网类型。 */
#define ETHTSYN_ETHERTYPE           ((uint16)0x88F7U)

/**
 * @brief 与 StbM_TimeStampType 二进制兼容的本地时间戳。
 *
 * StbM 未随本模块一起编译时也要能链接，因此只在本地声明原型。
 */
typedef struct EthTSyn_StbMTimeType_tag {
    uint32 seconds;
    uint32 nanoseconds;
} EthTSyn_StbMTimeType;

extern Std_ReturnType StbM_UpdateTime(uint8 timeBaseId, const void *time);

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief 本地时钟标识（写入同步报文尾部）。 */
static const uint8 EthTSyn_ClockIdentity[6] = { 0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U };

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static EthTSyn_TimeType EthTSyn_LocalTime;
static EthTSyn_TimeType EthTSyn_Offset;
static uint8 EthTSyn_TxBuffer[ETHTSYN_SYNC_LENGTH];
static uint16 EthTSyn_SequenceId;
static uint16 EthTSyn_LastSequenceId;
static uint16 EthTSyn_SyncCounter;
static uint16 EthTSyn_TimeoutCounter;
static uint32 EthTSyn_RxFrames;
static uint32 EthTSyn_RxDropped;
static uint32 EthTSyn_TxFrames;
static uint32 EthTSyn_SyncTimeouts;
static EthTSyn_RoleType EthTSyn_Role;
static boolean EthTSyn_Synchronized;
static boolean EthTSyn_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  大端读取 16 位。
 */
static uint16 EthTSyn_ReadBe16(const uint8 *data)
{
    return (uint16)(((uint16)data[0] << 8) | (uint16)data[1]);
}

/**
 * @brief  大端读取 32 位。
 */
static uint32 EthTSyn_ReadBe32(const uint8 *data)
{
    return ((uint32)data[0] << 24) | ((uint32)data[1] << 16) |
           ((uint32)data[2] << 8) | ((uint32)data[3]);
}

/**
 * @brief  大端读取 48 位（高 16 位恒为 0）。
 */
static uint32 EthTSyn_ReadBe48(const uint8 *data)
{
    uint32 value = 0UL;
    uint8 i;

    for (i = 0U; i < 6U; ++i) {
        value = (value << 8) | (uint32)data[i];
    }
    return value;
}

/**
 * @brief  大端写入 16 位。
 */
static void EthTSyn_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8);
    data[1] = (uint8)(value & 0x00FFU);
}

/**
 * @brief  大端写入 32 位。
 */
static void EthTSyn_WriteBe32(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value >> 24);
    data[1] = (uint8)((value >> 16) & 0x000000FFUL);
    data[2] = (uint8)((value >> 8) & 0x000000FFUL);
    data[3] = (uint8)(value & 0x000000FFUL);
}

/**
 * @brief  大端写入 48 位。
 */
static void EthTSyn_WriteBe48(uint8 *data, uint32 value)
{
    uint8 i;

    for (i = 0U; i < 6U; ++i) {
        data[5U - i] = (uint8)(value & 0x000000FFUL);
        value >>= 8;
    }
}

/**
 * @brief  时间值加纳秒（自动进位）。
 */
static void EthTSyn_AddNanoseconds(EthTSyn_TimeType *time, uint32 nanoseconds)
{
    time->Nanoseconds += nanoseconds;
    while (time->Nanoseconds >= ETHTSYN_NS_PER_SECOND) {
        time->Nanoseconds -= ETHTSYN_NS_PER_SECOND;
        ++time->Seconds;
    }
}

/**
 * @brief  计算 lhs - rhs，结果非负时写入 out，否则钳位为 0。
 */
static void EthTSyn_SubtractTime(EthTSyn_TimeType *out,
                                 const EthTSyn_TimeType *lhs,
                                 const EthTSyn_TimeType *rhs)
{
    if (lhs->Seconds > rhs->Seconds) {
        out->Seconds = lhs->Seconds - rhs->Seconds;
        if (lhs->Nanoseconds >= rhs->Nanoseconds) {
            out->Nanoseconds = lhs->Nanoseconds - rhs->Nanoseconds;
        } else {
            --out->Seconds;
            out->Nanoseconds = lhs->Nanoseconds + ETHTSYN_NS_PER_SECOND -
                               rhs->Nanoseconds;
        }
    } else if (lhs->Seconds == rhs->Seconds) {
        out->Seconds = 0UL;
        out->Nanoseconds = (lhs->Nanoseconds >= rhs->Nanoseconds)
                               ? (lhs->Nanoseconds - rhs->Nanoseconds)
                               : 0UL;
    } else {
        out->Seconds = 0UL;
        out->Nanoseconds = 0UL;
    }
}

/**
 * @brief  计算 lhs + rhs。
 */
static void EthTSyn_AddTime(EthTSyn_TimeType *out,
                            const EthTSyn_TimeType *lhs,
                            const EthTSyn_TimeType *rhs)
{
    out->Nanoseconds = lhs->Nanoseconds + rhs->Nanoseconds;
    out->Seconds = lhs->Seconds + rhs->Seconds;
    if (out->Nanoseconds >= ETHTSYN_NS_PER_SECOND) {
        out->Nanoseconds -= ETHTSYN_NS_PER_SECOND;
        ++out->Seconds;
    }
}

/**
 * @brief  读取当前全局时间（本地时钟 + 偏移）。
 */
static void EthTSyn_CurrentTime(EthTSyn_TimeType *time)
{
    EthTSyn_AddTime(time, &EthTSyn_LocalTime, &EthTSyn_Offset);
}

/**
 * @brief  用当前时间组帧并发送 Sync。
 */
static Std_ReturnType EthTSyn_SendSync(void)
{
    EthTSyn_TimeType now;
    PduInfoType info;
    uint8 i;

    EthTSyn_CurrentTime(&now);

    EthTSyn_TxBuffer[0] = ETHTSYN_TYPE_SYNC;
    EthTSyn_TxBuffer[1] = 0x00U;
    EthTSyn_WriteBe16(&EthTSyn_TxBuffer[2], EthTSyn_SequenceId);
    EthTSyn_WriteBe48(&EthTSyn_TxBuffer[4], now.Seconds);
    EthTSyn_WriteBe32(&EthTSyn_TxBuffer[10], now.Nanoseconds);
    for (i = 0U; i < 6U; ++i) {
        EthTSyn_TxBuffer[14U + i] = EthTSyn_ClockIdentity[i];
    }
    ++EthTSyn_SequenceId;

    info.SduDataPtr = EthTSyn_TxBuffer;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = ETHTSYN_SYNC_LENGTH;
    {
        Std_ReturnType ret = EthIf_Transmit(ETHTSYN_SYNC_PDU_ID, &info);
        if (ret == E_OK) {
            ++EthTSyn_TxFrames;
        }
        return ret;
    }
}

void EthTSyn_Init(void)
{
    EthIf_Init();

    EthTSyn_LocalTime.Seconds = 0UL;
    EthTSyn_LocalTime.Nanoseconds = 0UL;
    EthTSyn_Offset.Seconds = 0UL;
    EthTSyn_Offset.Nanoseconds = 0UL;
    EthTSyn_SequenceId = 0U;
    EthTSyn_LastSequenceId = 0U;
    EthTSyn_SyncCounter = 0U;
    EthTSyn_TimeoutCounter = 0U;
    EthTSyn_RxFrames = 0UL;
    EthTSyn_RxDropped = 0UL;
    EthTSyn_TxFrames = 0UL;
    EthTSyn_SyncTimeouts = 0UL;
    EthTSyn_Role = ETHTSYN_ROLE_MASTER;
    EthTSyn_Synchronized = FALSE;
    EthTSyn_Initialized = TRUE;

    (void)EthIf_RegisterRxHandler(ETHTSYN_SYNC_PDU_ID, EthTSyn_RxIndication);
}

void EthTSyn_MainFunction(void)
{
    uint32 elapsed;

    if (EthTSyn_Initialized == FALSE) {
        return;
    }

    /* 本地时钟按主函数周期推进。 */
    elapsed = (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS * 1000000UL;
    EthTSyn_AddNanoseconds(&EthTSyn_LocalTime, elapsed);

    if (EthTSyn_Synchronized == TRUE) {
        if (EthTSyn_TimeoutCounter < ETHTSYN_TIMEOUT_CYCLES) {
            ++EthTSyn_TimeoutCounter;
        }
        if (EthTSyn_TimeoutCounter >= ETHTSYN_TIMEOUT_CYCLES) {
            /* 失步：保留最后偏移继续推算，但不再宣称已同步。 */
            EthTSyn_Synchronized = FALSE;
            ++EthTSyn_SyncTimeouts;
        }
        EthTSyn_SyncCounter = 0U;
    } else if (EthTSyn_Role == ETHTSYN_ROLE_MASTER) {
        ++EthTSyn_SyncCounter;
        if (EthTSyn_SyncCounter >= ETHTSYN_SYNC_INTERVAL) {
            EthTSyn_SyncCounter = 0U;
            (void)EthTSyn_SendSync();
        }
    } else {
        EthTSyn_SyncCounter = 0U;
    }
}

Std_ReturnType EthTSyn_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    if (EthTSyn_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (TxPduId != ETHTSYN_SYNC_PDU_ID) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    if (PduInfoPtr == NULL_PTR) {
        return EthTSyn_SendSync();
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduLength != ETHTSYN_SYNC_LENGTH) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    return EthIf_Transmit(ETHTSYN_SYNC_PDU_ID, PduInfoPtr);
}

void EthTSyn_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    const uint8 *frame;
    const uint8 *payload;
    EthTSyn_TimeType received;
    EthTSyn_TimeType localNow;
    EthTSyn_StbMTimeType stbmTime;
    uint32 seconds;
    uint32 nanoseconds;

    (void)RxPduId;

    if (EthTSyn_Initialized == FALSE) {
        return;
    }
    if (PduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_RX_INDICATION, BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduLength >= (uint16)(ETHTSYN_HEADER_LENGTH + ETHTSYN_SYNC_LENGTH)) {
        /* 常规路径：EthIf 注入的完整以太网帧。 */
        frame = PduInfoPtr->SduDataPtr;
        if (EthTSyn_ReadBe16(&frame[12]) != ETHTSYN_ETHERTYPE) {
            ++EthTSyn_RxDropped;
            return;
        }
        payload = &frame[ETHTSYN_HEADER_LENGTH];
    } else if (PduInfoPtr->SduLength >= ETHTSYN_SYNC_LENGTH) {
        /* 允许上层直接投递 20 字节同步载荷。 */
        payload = PduInfoPtr->SduDataPtr;
    } else {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_RX_INDICATION, BSW_E_PARAM_LENGTH);
        return;
    }

    if ((payload[0] != ETHTSYN_TYPE_SYNC) && (payload[0] != ETHTSYN_TYPE_FOLLOW_UP)) {
        ++EthTSyn_RxDropped;
        return;
    }

    seconds = EthTSyn_ReadBe48(&payload[4]);
    nanoseconds = EthTSyn_ReadBe32(&payload[10]);
    if (nanoseconds >= ETHTSYN_NS_PER_SECOND) {
        ++EthTSyn_RxDropped;
        return;
    }

    received.Seconds = seconds;
    received.Nanoseconds = nanoseconds;
    localNow = EthTSyn_LocalTime;
    EthTSyn_SubtractTime(&EthTSyn_Offset, &received, &localNow);

    EthTSyn_LastSequenceId = EthTSyn_ReadBe16(&payload[2]);
    EthTSyn_Synchronized = TRUE;
    EthTSyn_TimeoutCounter = 0U;
    ++EthTSyn_RxFrames;

    /* 把测量到的全局时间交给 StbM（二进制兼容的本地结构）。 */
    stbmTime.seconds = received.Seconds;
    stbmTime.nanoseconds = received.Nanoseconds;
    (void)StbM_UpdateTime(ETHTSYN_TIME_BASE_ID, &stbmTime);
}

Std_ReturnType EthTSyn_GetTime(uint32 *seconds, uint32 *nanoseconds)
{
    EthTSyn_TimeType now;

    if (EthTSyn_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((seconds == NULL_PTR) || (nanoseconds == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    EthTSyn_CurrentTime(&now);
    *seconds = now.Seconds;
    *nanoseconds = now.Nanoseconds;
    return E_OK;
}

boolean EthTSyn_IsSynchronized(void)
{
    return EthTSyn_Synchronized;
}

Std_ReturnType EthTSyn_SetRole(EthTSyn_RoleType role)
{
    if (EthTSyn_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (role > ETHTSYN_ROLE_SLAVE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_SET_MODE,
                       BSW_E_PARAM_MODE);
        return E_NOT_OK;
    }
    EthTSyn_Role = role;
    return E_OK;
}

Std_ReturnType EthTSyn_GetRole(EthTSyn_RoleType *role)
{
    if (role == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *role = EthTSyn_Role;
    return E_OK;
}

Std_ReturnType EthTSyn_GetStatistics(EthTSyn_StatisticsType *stats)
{
    if (stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    stats->RxFrames = EthTSyn_RxFrames;
    stats->RxDropped = EthTSyn_RxDropped;
    stats->TxFrames = EthTSyn_TxFrames;
    stats->SyncTimeouts = EthTSyn_SyncTimeouts;
    return E_OK;
}

void EthTSyn_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_ETHTSYN;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
