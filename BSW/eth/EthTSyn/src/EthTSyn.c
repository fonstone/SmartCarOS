/**
 * @file    EthTSyn.c
 * @brief   EthTSyn 实现：兼容 20 字节同步格式 + 完整 gPTP Pdelay/BMCA/漂移伺服。
 */

#include "EthTSyn.h"
#include "EthIf.h"
#include "Det.h"

#include <string.h>

#ifndef ETHTSYN_NS_PER_SECOND
#define ETHTSYN_NS_PER_SECOND       ((uint32)1000000000UL)
#endif
#ifndef ETHTSYN_NS_PER_MS
#define ETHTSYN_NS_PER_MS           ((uint64)1000000ULL)
#endif

/** @brief 旧格式同步报文类型。 */
#define ETHTSYN_TYPE_SYNC           ((uint8)0x00U)
#define ETHTSYN_TYPE_FOLLOW_UP      ((uint8)0x02U)
/** @brief gPTP 扩展报文类型。 */
#define ETHTSYN_GPTP_SYNC           ((uint8)0x00U)
#define ETHTSYN_GPTP_FOLLOW_UP      ((uint8)0x08U)
#define ETHTSYN_GPTP_PDELAY_REQ     ((uint8)0x02U)
#define ETHTSYN_GPTP_PDELAY_RESP    ((uint8)0x03U)
#define ETHTSYN_GPTP_PDELAY_FUP     ((uint8)0x0AU)
/** @brief gPTP 以太网类型。 */
#define ETHTSYN_ETHERTYPE           ((uint16)0x88F7U)

/**
 * @brief 与 StbM_TimeStampType 二进制兼容的本地时间戳。
 */
typedef struct EthTSyn_StbMTimeType_tag {
    uint32 seconds;
    uint32 nanoseconds;
} EthTSyn_StbMTimeType;

extern Std_ReturnType StbM_UpdateTime(uint8 timeBaseId, const void *time);

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief 本地默认时钟标识（8 字节）。 */
static const uint8 EthTSyn_DefaultClockIdentity[8] = {
    0x02U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x00U, 0x01U
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static EthTSyn_TimeType EthTSyn_LocalTime;
static EthTSyn_TimeType EthTSyn_Offset;
static uint8 EthTSyn_TxBuffer[ETHTSYN_GPTP_LENGTH];
static uint8 EthTSyn_ClockIdentity[8];
static uint8 EthTSyn_Priority1;
static uint8 EthTSyn_Priority2;
static uint16 EthTSyn_SequenceId;
static uint16 EthTSyn_PdelaySeq;
static uint16 EthTSyn_LastSequenceId;
static uint16 EthTSyn_SyncCounter;
static uint16 EthTSyn_PdelayCounter;
static uint16 EthTSyn_TimeoutCounter;
static uint32 EthTSyn_RxFrames;
static uint32 EthTSyn_RxDropped;
static uint32 EthTSyn_TxFrames;
static uint32 EthTSyn_SyncTimeouts;
static uint32 EthTSyn_PdelayReqSent;
static uint32 EthTSyn_PdelayRespSent;
static uint32 EthTSyn_PdelayMeasured;
static uint32 EthTSyn_BmcaSwitches;
static uint32 EthTSyn_DriftUpdates;
static EthTSyn_RoleType EthTSyn_Role;
static boolean EthTSyn_Synchronized;
static boolean EthTSyn_Initialized;
/** @brief Pdelay 测量暂存时间戳（ns）。 */
static uint64 EthTSyn_PdelayT1;
static uint64 EthTSyn_PdelayT2;
static uint64 EthTSyn_PdelayT3;
static uint16 EthTSyn_PdelayReqSeq;
static boolean EthTSyn_PdelayPending;
static boolean EthTSyn_PdelayReqPending;
static sint32 EthTSyn_PeerDelayNs;
static sint32 EthTSyn_DriftNsPerSec;
static sint32 EthTSyn_LastOffsetNs;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static uint16 EthTSyn_ReadBe16(const uint8 *data)
{
    return (uint16)(((uint16)data[0] << 8) | (uint16)data[1]);
}

static uint32 EthTSyn_ReadBe32(const uint8 *data)
{
    return ((uint32)data[0] << 24) | ((uint32)data[1] << 16) |
           ((uint32)data[2] << 8) | ((uint32)data[3]);
}

static uint32 EthTSyn_ReadBe48(const uint8 *data)
{
    uint32 value = 0UL;
    uint8 i;

    for (i = 0U; i < 6U; ++i) {
        value = (value << 8) | (uint32)data[i];
    }
    return value;
}

static void EthTSyn_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8);
    data[1] = (uint8)(value & 0x00FFU);
}

static void EthTSyn_WriteBe32(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value >> 24);
    data[1] = (uint8)((value >> 16) & 0x000000FFUL);
    data[2] = (uint8)((value >> 8) & 0x000000FFUL);
    data[3] = (uint8)(value & 0x000000FFUL);
}

static void EthTSyn_WriteBe48(uint8 *data, uint32 value)
{
    uint8 i;

    for (i = 0U; i < 6U; ++i) {
        data[5U - i] = (uint8)(value & 0x000000FFUL);
        value >>= 8;
    }
}

static void EthTSyn_AddNanoseconds(EthTSyn_TimeType *time, uint32 nanoseconds)
{
    time->Nanoseconds += nanoseconds;
    while (time->Nanoseconds >= ETHTSYN_NS_PER_SECOND) {
        time->Nanoseconds -= ETHTSYN_NS_PER_SECOND;
        ++time->Seconds;
    }
}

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

static uint64 EthTSyn_ToNs(const EthTSyn_TimeType *time)
{
    return ((uint64)time->Seconds * (uint64)ETHTSYN_NS_PER_SECOND) +
           (uint64)time->Nanoseconds;
}

static void EthTSyn_CurrentTime(EthTSyn_TimeType *time)
{
    EthTSyn_AddTime(time, &EthTSyn_LocalTime, &EthTSyn_Offset);
}

static void EthTSyn_WriteTimestamp(uint8 *buffer, const EthTSyn_TimeType *time)
{
    EthTSyn_WriteBe48(&buffer[0], time->Seconds);
    EthTSyn_WriteBe32(&buffer[6], time->Nanoseconds);
}

static void EthTSyn_ReadTimestamp(const uint8 *buffer, EthTSyn_TimeType *time)
{
    time->Seconds = EthTSyn_ReadBe48(&buffer[0]);
    time->Nanoseconds = EthTSyn_ReadBe32(&buffer[6]);
}

static Std_ReturnType EthTSyn_SendExtended(uint8 SubType, uint16 Seq,
                                           const uint8 *Ts1,
                                           const uint8 *Ts2)
{
    PduInfoType info;
    EthTSyn_TimeType now;
    Std_ReturnType ret;
    uint8 i;

    EthTSyn_CurrentTime(&now);
    (void)memset(EthTSyn_TxBuffer, 0, sizeof(EthTSyn_TxBuffer));
    EthTSyn_TxBuffer[0] = SubType;
    EthTSyn_TxBuffer[1] = 0x00U;
    EthTSyn_WriteBe16(&EthTSyn_TxBuffer[2], Seq);
    for (i = 0U; i < 8U; ++i) {
        EthTSyn_TxBuffer[4U + i] = EthTSyn_ClockIdentity[i];
    }
    if (Ts1 != NULL_PTR) {
        for (i = 0U; i < 10U; ++i) {
            EthTSyn_TxBuffer[12U + i] = Ts1[i];
        }
    } else {
        EthTSyn_WriteTimestamp(&EthTSyn_TxBuffer[12], &now);
    }
    EthTSyn_TxBuffer[34] = EthTSyn_Priority1;
    EthTSyn_TxBuffer[35] = EthTSyn_Priority2;
    for (i = 0U; i < 8U; ++i) {
        EthTSyn_TxBuffer[36U + i] = EthTSyn_ClockIdentity[i];
    }
    if (Ts2 != NULL_PTR) {
        for (i = 0U; i < 10U; ++i) {
            EthTSyn_TxBuffer[44U + i] = Ts2[i];
        }
    }
    info.SduDataPtr = EthTSyn_TxBuffer;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = ETHTSYN_GPTP_LENGTH;
    ret = EthIf_Transmit(ETHTSYN_SYNC_PDU_ID, &info);
    if (ret == E_OK) {
        ++EthTSyn_TxFrames;
    }
    return ret;
}

static Std_ReturnType EthTSyn_SendSync(void)
{
    PduInfoType info;
    EthTSyn_TimeType now;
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

static Std_ReturnType EthTSyn_SendPdelayReqInternal(void)
{
    uint8 reserved[10] = { 0U };
    EthTSyn_TimeType now;
    uint64 nowNs;
    Std_ReturnType ret;

    EthTSyn_CurrentTime(&now);
    nowNs = EthTSyn_ToNs(&now);
    EthTSyn_PdelayT1 = nowNs;
    EthTSyn_PdelayReqSeq = EthTSyn_PdelaySeq;
    ++EthTSyn_PdelaySeq;
    EthTSyn_PdelayPending = TRUE;
    EthTSyn_PdelayReqPending = TRUE;
    EthTSyn_WriteTimestamp(reserved, &now);
    ret = EthTSyn_SendExtended(ETHTSYN_GPTP_PDELAY_REQ,
                               EthTSyn_PdelayReqSeq, reserved, NULL_PTR);
    if (ret == E_OK) {
        ++EthTSyn_PdelayReqSent;
    }
    return ret;
}

Std_ReturnType EthTSyn_SendPdelayReq(void)
{
    if (EthTSyn_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    return EthTSyn_SendPdelayReqInternal();
}

void EthTSyn_Init(void)
{
    EthIf_Init();
    EthTSyn_LocalTime.Seconds = 0UL;
    EthTSyn_LocalTime.Nanoseconds = 0UL;
    EthTSyn_Offset.Seconds = 0UL;
    EthTSyn_Offset.Nanoseconds = 0UL;
    (void)memcpy(EthTSyn_ClockIdentity, EthTSyn_DefaultClockIdentity, 8U);
    EthTSyn_Priority1 = 248U;
    EthTSyn_Priority2 = 248U;
    EthTSyn_SequenceId = 0U;
    EthTSyn_PdelaySeq = 0U;
    EthTSyn_LastSequenceId = 0U;
    EthTSyn_SyncCounter = 0U;
    EthTSyn_PdelayCounter = 0U;
    EthTSyn_TimeoutCounter = 0U;
    EthTSyn_RxFrames = 0UL;
    EthTSyn_RxDropped = 0UL;
    EthTSyn_TxFrames = 0UL;
    EthTSyn_SyncTimeouts = 0UL;
    EthTSyn_PdelayReqSent = 0UL;
    EthTSyn_PdelayRespSent = 0UL;
    EthTSyn_PdelayMeasured = 0UL;
    EthTSyn_BmcaSwitches = 0UL;
    EthTSyn_DriftUpdates = 0UL;
    EthTSyn_Role = ETHTSYN_ROLE_MASTER;
    EthTSyn_Synchronized = FALSE;
    EthTSyn_PdelayT1 = 0ULL;
    EthTSyn_PdelayT2 = 0ULL;
    EthTSyn_PdelayT3 = 0ULL;
    EthTSyn_PdelayReqSeq = 0U;
    EthTSyn_PdelayPending = FALSE;
    EthTSyn_PdelayReqPending = FALSE;
    EthTSyn_PeerDelayNs = 0;
    EthTSyn_DriftNsPerSec = 0;
    EthTSyn_LastOffsetNs = 0;
    EthTSyn_Initialized = TRUE;
    (void)EthIf_RegisterRxHandler(ETHTSYN_SYNC_PDU_ID, EthTSyn_RxIndication);
}

void EthTSyn_MainFunction(void)
{
    uint32 elapsed;
    sint64 correction;

    if (EthTSyn_Initialized == FALSE) {
        return;
    }
    elapsed = (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS * 1000000UL;
    correction = (sint64)EthTSyn_DriftNsPerSec *
                 (sint64)BSW_CFG_MAIN_FUNCTION_PERIOD_MS / 1000;
    if (correction != 0) {
        if (correction > 0) {
            EthTSyn_AddNanoseconds(&EthTSyn_LocalTime,
                                   (uint32)correction);
        } else {
            uint32 back = (uint32)(-correction);

            if (back < EthTSyn_LocalTime.Nanoseconds) {
                EthTSyn_LocalTime.Nanoseconds -= back;
            } else {
                back -= EthTSyn_LocalTime.Nanoseconds;
                EthTSyn_LocalTime.Nanoseconds = 0U;
                if (EthTSyn_LocalTime.Seconds > 0UL) {
                    --EthTSyn_LocalTime.Seconds;
                    EthTSyn_LocalTime.Nanoseconds =
                        ETHTSYN_NS_PER_SECOND - (back % ETHTSYN_NS_PER_SECOND);
                }
            }
        }
    }
    EthTSyn_AddNanoseconds(&EthTSyn_LocalTime, elapsed);

    if (EthTSyn_Synchronized == TRUE) {
        if (EthTSyn_TimeoutCounter < ETHTSYN_TIMEOUT_CYCLES) {
            ++EthTSyn_TimeoutCounter;
        }
        if (EthTSyn_TimeoutCounter >= ETHTSYN_TIMEOUT_CYCLES) {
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

    ++EthTSyn_PdelayCounter;
    if (EthTSyn_PdelayCounter >= ETHTSYN_PDELAY_INTERVAL) {
        EthTSyn_PdelayCounter = 0U;
        if ((EthTSyn_Role == ETHTSYN_ROLE_SLAVE) ||
            (EthTSyn_Synchronized != FALSE)) {
            (void)EthTSyn_SendPdelayReqInternal();
        }
    }
}

Std_ReturnType EthTSyn_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    if (EthTSyn_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (TxPduId != ETHTSYN_SYNC_PDU_ID) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_TRANSMIT,
                       BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (PduInfoPtr == NULL_PTR) {
        return EthTSyn_SendSync();
    }
    if (PduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((PduInfoPtr->SduLength != ETHTSYN_SYNC_LENGTH) &&
        (PduInfoPtr->SduLength != ETHTSYN_GPTP_LENGTH)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    return EthIf_Transmit(ETHTSYN_SYNC_PDU_ID, PduInfoPtr);
}

static void EthTSyn_HandleExtended(const uint8 *payload)
{
    uint8 subtype = payload[0];
    EthTSyn_TimeType received;
    EthTSyn_TimeType localNow;
    EthTSyn_TimeType offset;
    EthTSyn_StbMTimeType stbmTime;
    EthTSyn_TimeType t2;
    EthTSyn_TimeType t3;
    uint64 t1;
    uint64 t2Ns;
    uint64 t3Ns;
    uint64 t4;
    sint64 delay;
    uint8 remoteId[8];
    uint8 i;

    EthTSyn_ReadTimestamp(&payload[12], &received);
    switch (subtype) {
    case ETHTSYN_GPTP_SYNC:
        for (i = 0U; i < 8U; ++i) {
            remoteId[i] = payload[36U + i];
        }
        (void)EthTSyn_RunBmca(remoteId, payload[34], payload[35], NULL_PTR);
        EthTSyn_LastSequenceId = EthTSyn_ReadBe16(&payload[2]);
        ++EthTSyn_RxFrames;
        break;

    case ETHTSYN_GPTP_FOLLOW_UP:
        if (received.Nanoseconds >= ETHTSYN_NS_PER_SECOND) {
            ++EthTSyn_RxDropped;
            return;
        }
        localNow = EthTSyn_LocalTime;
        EthTSyn_SubtractTime(&offset, &received, &localNow);
        EthTSyn_LastOffsetNs = (sint32)(EthTSyn_ToNs(&received) -
                                        EthTSyn_ToNs(&localNow));
        EthTSyn_Offset = offset;
        EthTSyn_DriftNsPerSec = EthTSyn_LastOffsetNs;
        ++EthTSyn_DriftUpdates;
        EthTSyn_Synchronized = TRUE;
        EthTSyn_TimeoutCounter = 0U;
        ++EthTSyn_RxFrames;
        stbmTime.seconds = received.Seconds;
        stbmTime.nanoseconds = received.Nanoseconds;
        (void)StbM_UpdateTime(ETHTSYN_TIME_BASE_ID, &stbmTime);
        break;

    case ETHTSYN_GPTP_PDELAY_REQ:
    {
        uint8 ts1[10];
        uint8 ts3[10];
        uint8 ts2[10];
        EthTSyn_TimeType now;

        EthTSyn_CurrentTime(&now);
        EthTSyn_PdelayT2 = EthTSyn_ToNs(&now);
        EthTSyn_WriteTimestamp(&ts2[0], &now);
        EthTSyn_AddNanoseconds(&now, 1000U);
        EthTSyn_PdelayT3 = EthTSyn_ToNs(&now);
        EthTSyn_WriteTimestamp(&ts3[0], &now);
        (void)memcpy(ts1, &payload[12], 10U);
        ++EthTSyn_PdelayRespSent;
        (void)EthTSyn_SendExtended(ETHTSYN_GPTP_PDELAY_RESP,
                                   EthTSyn_ReadBe16(&payload[2]), ts2,
                                   NULL_PTR);
        ++EthTSyn_PdelayRespSent;
        (void)EthTSyn_SendExtended(ETHTSYN_GPTP_PDELAY_FUP,
                                   EthTSyn_ReadBe16(&payload[2]), ts2, ts3);
        ++EthTSyn_RxFrames;
        break;
    }

    case ETHTSYN_GPTP_PDELAY_RESP:
        EthTSyn_ReadTimestamp(&payload[12], &t2);
        EthTSyn_PdelayT2 = EthTSyn_ToNs(&t2);
        ++EthTSyn_RxFrames;
        break;

    case ETHTSYN_GPTP_PDELAY_FUP:
        if (EthTSyn_PdelayReqPending != FALSE) {
            EthTSyn_ReadTimestamp(&payload[12], &t2);
            EthTSyn_ReadTimestamp(&payload[44], &t3);
            t1 = EthTSyn_PdelayT1;
            t2Ns = EthTSyn_ToNs(&t2);
            t3Ns = EthTSyn_ToNs(&t3);
            localNow = EthTSyn_LocalTime;
            t4 = EthTSyn_ToNs(&localNow);
            delay = ((sint64)t4 - (sint64)t1) -
                    ((sint64)t3Ns - (sint64)t2Ns);
            EthTSyn_PeerDelayNs = (sint32)(delay / 2);
            EthTSyn_PdelayPending = FALSE;
            EthTSyn_PdelayReqPending = FALSE;
            ++EthTSyn_PdelayMeasured;
        }
        ++EthTSyn_RxFrames;
        break;

    default:
        ++EthTSyn_RxDropped;
        break;
    }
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
    uint16 payloadLength;

    (void)RxPduId;
    if (EthTSyn_Initialized == FALSE) {
        return;
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (PduInfoPtr->SduLength >=
        (uint16)(ETHTSYN_HEADER_LENGTH + ETHTSYN_SYNC_LENGTH)) {
        frame = PduInfoPtr->SduDataPtr;
        if (EthTSyn_ReadBe16(&frame[12]) != ETHTSYN_ETHERTYPE) {
            ++EthTSyn_RxDropped;
            return;
        }
        payload = &frame[ETHTSYN_HEADER_LENGTH];
        payloadLength = (uint16)(PduInfoPtr->SduLength -
                                 ETHTSYN_HEADER_LENGTH);
    } else if (PduInfoPtr->SduLength >= ETHTSYN_SYNC_LENGTH) {
        payload = PduInfoPtr->SduDataPtr;
        payloadLength = PduInfoPtr->SduLength;
    } else {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_LENGTH);
        return;
    }

    if (payloadLength >= ETHTSYN_GPTP_LENGTH) {
        uint8 subtype = payload[0];
        if ((subtype == ETHTSYN_GPTP_SYNC) ||
            (subtype == ETHTSYN_GPTP_FOLLOW_UP) ||
            (subtype == ETHTSYN_GPTP_PDELAY_REQ) ||
            (subtype == ETHTSYN_GPTP_PDELAY_RESP) ||
            (subtype == ETHTSYN_GPTP_PDELAY_FUP)) {
            EthTSyn_HandleExtended(payload);
            return;
        }
    }

    if ((payload[0] != ETHTSYN_TYPE_SYNC) &&
        (payload[0] != ETHTSYN_TYPE_FOLLOW_UP)) {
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
    stbmTime.seconds = received.Seconds;
    stbmTime.nanoseconds = received.Nanoseconds;
    (void)StbM_UpdateTime(ETHTSYN_TIME_BASE_ID, &stbmTime);
}

Std_ReturnType EthTSyn_GetTime(uint32 *seconds, uint32 *nanoseconds)
{
    EthTSyn_TimeType now;

    if (EthTSyn_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((seconds == NULL_PTR) || (nanoseconds == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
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

Std_ReturnType EthTSyn_SetPriority(uint8 Priority1, uint8 Priority2)
{
    if (EthTSyn_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    EthTSyn_Priority1 = Priority1;
    EthTSyn_Priority2 = Priority2;
    return E_OK;
}

Std_ReturnType EthTSyn_GetPriority(uint8 *Priority1, uint8 *Priority2)
{
    if ((Priority1 == NULL_PTR) || (Priority2 == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *Priority1 = EthTSyn_Priority1;
    *Priority2 = EthTSyn_Priority2;
    return E_OK;
}

Std_ReturnType EthTSyn_SetClockIdentity(const uint8 *ClockId)
{
    if (ClockId == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    (void)memcpy(EthTSyn_ClockIdentity, ClockId, 8U);
    return E_OK;
}

Std_ReturnType EthTSyn_GetClockIdentity(uint8 *ClockId)
{
    if (ClockId == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    (void)memcpy(ClockId, EthTSyn_ClockIdentity, 8U);
    return E_OK;
}

Std_ReturnType EthTSyn_RunBmca(const uint8 *RemoteClockId,
                               uint8 RemotePriority1, uint8 RemotePriority2,
                               EthTSyn_RoleType *NewRole)
{
    EthTSyn_RoleType newRole;
    uint16 localRank;
    uint16 remoteRank;
    sint8 idCmp;

    if ((EthTSyn_Initialized == FALSE) || (RemoteClockId == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    localRank = (uint16)(((uint16)EthTSyn_Priority1 << 8) |
                         (uint16)EthTSyn_Priority2);
    remoteRank = (uint16)(((uint16)RemotePriority1 << 8) |
                          (uint16)RemotePriority2);
    idCmp = (sint8)memcmp(EthTSyn_ClockIdentity, RemoteClockId, 8U);
    if ((localRank < remoteRank) ||
        ((localRank == remoteRank) && (idCmp < 0))) {
        newRole = ETHTSYN_ROLE_MASTER;
    } else {
        newRole = ETHTSYN_ROLE_SLAVE;
    }
    if (newRole != EthTSyn_Role) {
        EthTSyn_Role = newRole;
        ++EthTSyn_BmcaSwitches;
    }
    if (NewRole != NULL_PTR) {
        *NewRole = newRole;
    }
    return E_OK;
}

Std_ReturnType EthTSyn_GetPeerDelay(sint32 *DelayNs)
{
    if (DelayNs == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *DelayNs = EthTSyn_PeerDelayNs;
    return E_OK;
}

Std_ReturnType EthTSyn_GetDriftCorrection(sint32 *CorrectionNsPerSec)
{
    if (CorrectionNsPerSec == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *CorrectionNsPerSec = EthTSyn_DriftNsPerSec;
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
    stats->PdelayReqSent = EthTSyn_PdelayReqSent;
    stats->PdelayRespSent = EthTSyn_PdelayRespSent;
    stats->PdelayMeasured = EthTSyn_PdelayMeasured;
    stats->BmcaSwitches = EthTSyn_BmcaSwitches;
    stats->DriftUpdates = EthTSyn_DriftUpdates;
    return E_OK;
}

void EthTSyn_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_ETHTSYN, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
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
