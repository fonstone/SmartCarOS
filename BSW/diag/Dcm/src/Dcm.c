/**
 * @file    Dcm.c
 * @brief   Dcm 实现：UDS 服务分发、会话/安全状态机与 P2/P2* 超时定时。
 */

#include "Dcm.h"
#include "PduR.h"
#include "ComM.h"
#include "Dem.h"
#include "DoIP.h"
#include "Bsw_Vin.h"
#include "Det.h"

/* Vbl 提供的 Flash 编程接口（由存储/引导模块实现）。 */
extern Std_ReturnType Vbl_MemoryMemDataWrite(uint32 address, const uint8 *data,
                                            uint32 length);
extern Std_ReturnType Vbl_MemoryMemDataErase(uint32 address, uint32 length);

#define DCM_MAX_REQUEST_LENGTH      ((uint16)1026U)
#define DCM_MAX_RESPONSE_LENGTH     ((uint16)1024U)
#define DCM_MAX_TRANSFER_SIZE       ((uint16)1024U)
#define DCM_NUM_DIDS                ((uint8)4U)
#define DCM_DID_MAX_DATA            ((uint8)17U)
#define DCM_TX_PDU_ID               ((PduIdType)6U)
#define DCM_MAX_BLOCK_LENGTH        ((uint32)0x0402UL)
#define DCM_DTC_FORMAT_IDENTIFIER   ((uint8)0x01U)
#define DCM_STATUS_AVAILABILITY     ((uint8)0xFFU)

/** @brief 一个可读/可写的数据标识符。 */
typedef struct Dcm_DidType_tag {
    uint16  did;
    uint8   length;
    boolean writable;
    uint8   data[DCM_DID_MAX_DATA];
} Dcm_DidType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief VIN 出厂默认值（17 字节 ASCII）。 */
static const uint8 Dcm_DefaultVin[17] = {
    (uint8)'S', (uint8)'M', (uint8)'A', (uint8)'R', (uint8)'T', (uint8)'C',
    (uint8)'A', (uint8)'R', (uint8)'O', (uint8)'S', (uint8)'V', (uint8)'I',
    (uint8)'N', (uint8)'0', (uint8)'0', (uint8)'0', (uint8)'1'
};

/** @brief 备件号默认值（10 字节 ASCII）。 */
static const uint8 Dcm_DefaultSparePart[10] = {
    (uint8)'S', (uint8)'C', (uint8)'-', (uint8)'E', (uint8)'C',
    (uint8)'U', (uint8)'-', (uint8)'0', (uint8)'0', (uint8)'1'
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8   Dcm_RequestBuffer[DCM_MAX_REQUEST_LENGTH];
static uint8   Dcm_TxBuffer[DCM_MAX_RESPONSE_LENGTH];
static uint8   Dcm_LastResponse[DCM_MAX_RESPONSE_LENGTH];
static uint16  Dcm_LastResponseLength;
static uint8   Dcm_PendingNrc[3];
static uint16  Dcm_TxLength;
static uint8   Dcm_PendingSid;
static boolean Dcm_TxPending;
static boolean Dcm_PendingNrcSent;
static boolean Dcm_ServicePending;
static boolean Dcm_CompletingPending;
static PduIdType Dcm_RequestSource;
static PduIdType Dcm_PendingSource;
static PduIdType Dcm_TxSource;
static uint32  Dcm_P2Timer;
static uint32  Dcm_P2StarTimer;
static Dcm_DidType Dcm_Dids[DCM_NUM_DIDS];
static uint8   Dcm_ActiveSession;
static uint8   Dcm_SecurityLevel;
static uint32  Dcm_SeedState;
static uint32  Dcm_Seed;
static uint8   Dcm_SeedLevel;
static uint8   Dcm_BlockCounter;
static uint32  Dcm_DownloadAddress;
static uint32  Dcm_DownloadSize;
static uint32  Dcm_DownloadReceived;
static boolean Dcm_DownloadActive;
static uint32  Dcm_S3Timer;
static boolean Dcm_ResetRequested;
static uint32  Dcm_IoControlValue;
static boolean Dcm_ComMRequested;
static boolean Dcm_Initialized;
/* 安全访问失败计数/延时/锁定（按安全等级 1..3 索引）。 */
static uint8   Dcm_SecFailedAttempts[4];
static uint32  Dcm_SecDelayRemainingMs[4];
static uint32  Dcm_SecLockRemainingMs[4];
static uint8   Dcm_SecMaxAttempts;
static uint32  Dcm_SecDelayMs;
static uint32  Dcm_SecLockMs;
static boolean Dcm_SecResetOnSession;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static Dcm_DidType *Dcm_FindDid(uint16 did);
static uint32 Dcm_ParseBigEndian(const uint8 *data, uint8 length);
static void Dcm_EncodeBigEndian(uint8 *buffer, uint32 value, uint8 length);
static uint32 Dcm_GenerateSeed(void);
static uint32 Dcm_ComputeKey(uint8 level, uint32 seed);
static boolean Dcm_IsDoIPSource(PduIdType source);
static Std_ReturnType Dcm_TransmitBuffer(uint8 *buffer, uint16 length,
                                         PduIdType source);
static void Dcm_StartResponse(uint16 length, uint8 sid);
static void Dcm_SendNegative(uint8 sid, uint8 nrc);
static boolean Dcm_SuppressPositive(uint8 subfunction);
static void Dcm_ResetDownload(void);
static void Dcm_UpdateComMForSession(boolean nonDefault);
static void Dcm_ResetAllSecurityAttempts(void);
static void Dcm_ResetState(void);
static void Dcm_HandleSessionControl(const uint8 *data, uint16 length);
static void Dcm_HandleEcuReset(const uint8 *data, uint16 length);
static void Dcm_HandleReadDtcInformation(const uint8 *data, uint16 length);
static void Dcm_HandleReadDataByIdentifier(const uint8 *data, uint16 length);
static void Dcm_HandleSecurityAccess(const uint8 *data, uint16 length);
static void Dcm_HandleWriteDataByIdentifier(const uint8 *data, uint16 length);
static void Dcm_HandleIoControl(const uint8 *data, uint16 length);
static void Dcm_HandleRoutineControl(const uint8 *data, uint16 length);
static void Dcm_HandleRequestDownload(const uint8 *data, uint16 length);
static void Dcm_HandleTransferData(const uint8 *data, uint16 length);
static void Dcm_HandleRequestTransferExit(const uint8 *data, uint16 length);
static void Dcm_HandleTesterPresent(const uint8 *data, uint16 length);
static void Dcm_ProcessRequest(const uint8 *data, uint16 length);

/**
 * @brief  按 DID 查找表项。
 */
static Dcm_DidType *Dcm_FindDid(uint16 did)
{
    uint8 i;

    for (i = 0U; i < DCM_NUM_DIDS; ++i) {
        if (Dcm_Dids[i].did == did) {
            return &Dcm_Dids[i];
        }
    }
    return NULL_PTR;
}

/**
 * @brief  解析大端无符号整数。
 */
static uint32 Dcm_ParseBigEndian(const uint8 *data, uint8 length)
{
    uint32 value = 0UL;
    uint8 i;

    for (i = 0U; i < length; ++i) {
        value = (value << 8) | (uint32)data[i];
    }
    return value;
}

/**
 * @brief  以大端格式写入无符号整数。
 */
static void Dcm_EncodeBigEndian(uint8 *buffer, uint32 value, uint8 length)
{
    uint8 i;

    for (i = 0U; i < length; ++i) {
        uint8 shift = (uint8)(((length - 1U) - i) * 8U);
        buffer[i] = (uint8)((value >> shift) & 0xFFUL);
    }
}

/**
 * @brief  产生一次性安全种子（xorshift，非零）。
 */
static uint32 Dcm_GenerateSeed(void)
{
    Dcm_SeedState ^= (Dcm_SeedState << 13);
    Dcm_SeedState ^= (Dcm_SeedState >> 17);
    Dcm_SeedState ^= (Dcm_SeedState << 5);
    if (Dcm_SeedState == 0UL) {
        Dcm_SeedState = 0xA5A5A5A5UL;
    }
    return Dcm_SeedState;
}

/**
 * @brief  计算密钥：key = seed XOR 固定常量（按安全等级区分）。
 */
static uint32 Dcm_ComputeKey(uint8 level, uint32 seed)
{
    if (level == DCM_SECURITY_LEVEL_1) {
        return seed ^ 0x5A5A5A5AUL;
    }
    if (level == DCM_SECURITY_LEVEL_2) {
        return seed ^ 0xA5A5A5A5UL;
    }
    return seed ^ 0x3C3C3C3CUL;
}

/**
 * @brief  保存最近响应并更新长度（供追踪/测试）。
 */
static void Dcm_SaveLastResponse(const uint8 *buffer, uint16 length)
{
    uint16 i;
    uint16 copyLength = length;

    if (copyLength > DCM_MAX_RESPONSE_LENGTH) {
        copyLength = DCM_MAX_RESPONSE_LENGTH;
    }
    for (i = 0U; i < copyLength; ++i) {
        Dcm_LastResponse[i] = buffer[i];
    }
    Dcm_LastResponseLength = copyLength;
}

/**
 * @brief  判断源 PDU 是否属于 DoIP 诊断连接范围。
 */
static boolean Dcm_IsDoIPSource(PduIdType source)
{
    return ((source >= DOIP_DCM_RX_PDU_BASE) &&
            (source < (PduIdType)(DOIP_DCM_RX_PDU_BASE +
                                  DOIP_NUM_CONNECTIONS))) ? TRUE : FALSE;
}

/**
 * @brief  通过 PduR 或 DoIP 发送一帧诊断响应。
 */
static Std_ReturnType Dcm_TransmitBuffer(uint8 *buffer, uint16 length,
                                         PduIdType source)
{
    PduInfoType info;

    info.SduDataPtr = buffer;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = length;
    if (Dcm_IsDoIPSource(source) == TRUE) {
        return DoIP_Transmit((PduIdType)(source - DOIP_DCM_RX_PDU_BASE),
                             &info);
    }
    return PduR_DcmTransmit(DCM_TX_PDU_ID, &info);
}

/**
 * @brief  启动一次响应发送，失败时由 MainFunction 按 P2/P2* 重试。
 */
static void Dcm_StartResponse(uint16 length, uint8 sid)
{
    Dcm_SaveLastResponse(Dcm_TxBuffer, length);
    Dcm_TxLength = length;
    Dcm_TxSource = Dcm_RequestSource;
    if ((Dcm_ServicePending == FALSE) || (Dcm_CompletingPending == TRUE)) {
        Dcm_PendingSid = sid;
        Dcm_P2Timer = 0U;
        Dcm_P2StarTimer = 0U;
        Dcm_PendingNrcSent = FALSE;
        if (Dcm_CompletingPending == TRUE) {
            Dcm_CompletingPending = FALSE;
            Dcm_ServicePending = FALSE;
        }
    }

    if (Dcm_TransmitBuffer(Dcm_TxBuffer, length, Dcm_TxSource) == E_OK) {
        Dcm_TxPending = FALSE;
    } else {
        Dcm_TxPending = TRUE;
    }
}

/**
 * @brief  发送负响应 0x7F SID NRC。
 */
static void Dcm_SendNegative(uint8 sid, uint8 nrc)
{
    Dcm_TxBuffer[0] = DCM_SID_NEGATIVE_RESPONSE;
    Dcm_TxBuffer[1] = sid;
    Dcm_TxBuffer[2] = nrc;
    Dcm_StartResponse(3U, sid);
}

/**
 * @brief  判断子功能是否带“抑制肯定响应”位。
 */
static boolean Dcm_SuppressPositive(uint8 subfunction)
{
    return ((subfunction & 0x80U) != 0U) ? TRUE : FALSE;
}

/**
 * @brief  复位下载状态机。
 */
static void Dcm_ResetDownload(void)
{
    Dcm_DownloadActive = FALSE;
    Dcm_BlockCounter = 1U;
    Dcm_DownloadAddress = 0UL;
    Dcm_DownloadSize = 0UL;
    Dcm_DownloadReceived = 0UL;
}

/**
 * @brief  按会话状态请求/释放全通信。
 */
static void Dcm_UpdateComMForSession(boolean nonDefault)
{
    if (nonDefault == TRUE) {
        if (Dcm_ComMRequested == FALSE) {
            (void)ComM_RequestComMode(0U, COMM_FULL_COMMUNICATION);
            Dcm_ComMRequested = TRUE;
        }
    } else if (Dcm_ComMRequested == TRUE) {
        (void)ComM_RequestComMode(0U, COMM_NO_COMMUNICATION);
        Dcm_ComMRequested = FALSE;
    }
}

/**
 * @brief  复位会话、安全访问与下载状态（不改变初始化标志）。
 */
static void Dcm_ResetState(void)
{
    Dcm_ActiveSession = DCM_DEFAULT_SESSION;
    Dcm_SecurityLevel = DCM_SECURITY_LEVEL_NONE;
    Dcm_SeedLevel = 0U;
    Dcm_Seed = 0UL;
    Dcm_S3Timer = 0U;
    Dcm_Dids[0].data[0] = DCM_DEFAULT_SESSION;
    if (Dcm_SecResetOnSession != FALSE) {
        Dcm_ResetAllSecurityAttempts();
    }
    Dcm_ResetDownload();
}

/**
 * @brief  0x10 DiagnosticSessionControl。
 */
static void Dcm_HandleSessionControl(const uint8 *data, uint16 length)
{
    uint8 subfunction;
    uint8 session;

    if (length < 2U) {
        Dcm_SendNegative(DCM_SID_DIAGNOSTIC_SESSION_CONTROL,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    subfunction = data[1];
    session = (uint8)(subfunction & 0x7FU);

    if ((session != DCM_DEFAULT_SESSION) &&
        (session != DCM_PROGRAMMING_SESSION) &&
        (session != DCM_EXTENDED_SESSION) &&
        (session != DCM_SAFETY_SYSTEM_SESSION)) {
        Dcm_SendNegative(DCM_SID_DIAGNOSTIC_SESSION_CONTROL,
                         DCM_NRC_SUBFUNCTION_NOT_SUPPORTED);
        return;
    }

    if (Dcm_SetActiveSession(session) != E_OK) {
        Dcm_SendNegative(DCM_SID_DIAGNOSTIC_SESSION_CONTROL,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }

    if (Dcm_SuppressPositive(subfunction) == FALSE) {
        Dcm_TxBuffer[0] = (uint8)(DCM_SID_DIAGNOSTIC_SESSION_CONTROL + 0x40U);
        Dcm_TxBuffer[1] = session;
        Dcm_TxBuffer[2] = 0x00U;    /* P2 = 50 ms */
        Dcm_TxBuffer[3] = 0x32U;
        Dcm_TxBuffer[4] = 0x01U;    /* P2* = 5000 ms（单位 10 ms） */
        Dcm_TxBuffer[5] = 0xF4U;
        Dcm_StartResponse(6U, DCM_SID_DIAGNOSTIC_SESSION_CONTROL);
    }
}

/**
 * @brief  0x11 ECUReset。
 */
static void Dcm_HandleEcuReset(const uint8 *data, uint16 length)
{
    uint8 subfunction;

    if (length < 2U) {
        Dcm_SendNegative(DCM_SID_ECU_RESET, DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    subfunction = (uint8)(data[1] & 0x7FU);
    if ((subfunction < 0x01U) || (subfunction > 0x04U)) {
        Dcm_SendNegative(DCM_SID_ECU_RESET, DCM_NRC_SUBFUNCTION_NOT_SUPPORTED);
        return;
    }

    if (Dcm_SuppressPositive(data[1]) == FALSE) {
        Dcm_TxBuffer[0] = (uint8)(DCM_SID_ECU_RESET + 0x40U);
        Dcm_TxBuffer[1] = subfunction;
        Dcm_StartResponse(2U, DCM_SID_ECU_RESET);
    }

    Dcm_ResetRequested = TRUE;
}

/**
 * @brief  0x19 ReadDTCInformation（子功能 0x01 / 0x02）。
 */
static void Dcm_HandleReadDtcInformation(const uint8 *data, uint16 length)
{
    uint8 subfunction;
    uint8 mask;
    uint8 i;
    uint8 status;
    uint32 dtc;
    uint16 count;
    uint16 index;

    if (length < 3U) {
        Dcm_SendNegative(DCM_SID_READ_DTC_INFORMATION,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    subfunction = data[1];
    mask = data[2];

    if (subfunction == 0x01U) {
        count = 0U;
        for (i = 0U; i < (uint8)DEM_NUM_DTC; ++i) {
            if ((Dem_GetDTCByIndex(i, &dtc, &status) == E_OK) &&
                ((status & mask) != 0U)) {
                ++count;
            }
        }

        Dcm_TxBuffer[0] = (uint8)(DCM_SID_READ_DTC_INFORMATION + 0x40U);
        Dcm_TxBuffer[1] = subfunction;
        Dcm_TxBuffer[2] = DCM_STATUS_AVAILABILITY;
        Dcm_TxBuffer[3] = DCM_DTC_FORMAT_IDENTIFIER;
        Dcm_TxBuffer[4] = (uint8)((count >> 8) & 0xFFU);
        Dcm_TxBuffer[5] = (uint8)(count & 0xFFU);
        Dcm_StartResponse(6U, DCM_SID_READ_DTC_INFORMATION);
    } else if (subfunction == 0x02U) {
        index = 3U;
        Dcm_TxBuffer[0] = (uint8)(DCM_SID_READ_DTC_INFORMATION + 0x40U);
        Dcm_TxBuffer[1] = subfunction;
        Dcm_TxBuffer[2] = DCM_STATUS_AVAILABILITY;

        for (i = 0U; i < (uint8)DEM_NUM_DTC; ++i) {
            if ((Dem_GetDTCByIndex(i, &dtc, &status) == E_OK) &&
                ((status & mask) != 0U)) {
                Dcm_TxBuffer[index] = (uint8)((dtc >> 16) & 0xFFUL);
                Dcm_TxBuffer[index + 1U] = (uint8)((dtc >> 8) & 0xFFUL);
                Dcm_TxBuffer[index + 2U] = (uint8)(dtc & 0xFFUL);
                Dcm_TxBuffer[index + 3U] = status;
                index = (uint16)(index + 4U);
            }
        }

        Dcm_StartResponse(index, DCM_SID_READ_DTC_INFORMATION);
    } else if ((subfunction == 0x04U) || (subfunction == 0x06U)) {
        uint32 requestDtc;
        uint8 record;
        uint8 frameData[8];
        uint16 dataLen = 0U;

        if (length < 6U) {
            Dcm_SendNegative(DCM_SID_READ_DTC_INFORMATION,
                             DCM_NRC_INCORRECT_MESSAGE_LENGTH);
            return;
        }
        requestDtc = ((uint32)data[2] << 16U) |
                     ((uint32)data[3] << 8U) | (uint32)data[4];
        record = data[5];
        if ((record != 0x01U) ||
            (Dem_GetDTCStatus(requestDtc, &status) != E_OK)) {
            Dcm_SendNegative(DCM_SID_READ_DTC_INFORMATION,
                             DCM_NRC_REQUEST_OUT_OF_RANGE);
            return;
        }
        if (subfunction == 0x04U) {
            if (Dem_GetFreezeFrameData(requestDtc, record, frameData,
                                       &dataLen) != E_OK) {
                Dcm_SendNegative(DCM_SID_READ_DTC_INFORMATION,
                                 DCM_NRC_REQUEST_OUT_OF_RANGE);
                return;
            }
            Dcm_TxBuffer[0] = (uint8)(DCM_SID_READ_DTC_INFORMATION + 0x40U);
            Dcm_TxBuffer[1] = subfunction;
            Dcm_TxBuffer[2] = data[2];
            Dcm_TxBuffer[3] = data[3];
            Dcm_TxBuffer[4] = data[4];
            Dcm_TxBuffer[5] = status;
            Dcm_TxBuffer[6] = record;
            Dcm_TxBuffer[7] = 0x01U;
            Dcm_TxBuffer[8] = 0xF1U;
            Dcm_TxBuffer[9] = 0x00U;
            Dcm_TxBuffer[10] = (uint8)((dataLen >> 8U) & 0xFFU);
            Dcm_TxBuffer[11] = (uint8)(dataLen & 0xFFU);
            for (i = 0U; i < dataLen; ++i) {
                Dcm_TxBuffer[12U + i] = frameData[i];
            }
            Dcm_StartResponse((uint16)(12U + dataLen),
                              DCM_SID_READ_DTC_INFORMATION);
        } else {
            uint8 extLen = 0U;

            if (Dem_GetExtendedData(requestDtc, frameData, &extLen) != E_OK) {
                Dcm_SendNegative(DCM_SID_READ_DTC_INFORMATION,
                                 DCM_NRC_REQUEST_OUT_OF_RANGE);
                return;
            }
            Dcm_TxBuffer[0] = (uint8)(DCM_SID_READ_DTC_INFORMATION + 0x40U);
            Dcm_TxBuffer[1] = subfunction;
            Dcm_TxBuffer[2] = data[2];
            Dcm_TxBuffer[3] = data[3];
            Dcm_TxBuffer[4] = data[4];
            Dcm_TxBuffer[5] = status;
            Dcm_TxBuffer[6] = record;
            Dcm_TxBuffer[7] = extLen;
            for (i = 0U; i < extLen; ++i) {
                Dcm_TxBuffer[8U + i] = frameData[i];
            }
            Dcm_StartResponse((uint16)(8U + extLen),
                              DCM_SID_READ_DTC_INFORMATION);
        }
    } else {
        Dcm_SendNegative(DCM_SID_READ_DTC_INFORMATION,
                         DCM_NRC_SUBFUNCTION_NOT_SUPPORTED);
    }
}

/**
 * @brief  0x22 ReadDataByIdentifier。
 */
static void Dcm_HandleReadDataByIdentifier(const uint8 *data, uint16 length)
{
    Dcm_DidType *entry;
    uint16 did;
    uint8 i;

    if (length < 3U) {
        Dcm_SendNegative(DCM_SID_READ_DATA_BY_IDENTIFIER,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    did = (uint16)(((uint16)data[1] << 8) | (uint16)data[2]);
    entry = Dcm_FindDid(did);
    if (entry == NULL_PTR) {
        Dcm_SendNegative(DCM_SID_READ_DATA_BY_IDENTIFIER,
                         DCM_NRC_REQUEST_OUT_OF_RANGE);
        return;
    }
    if (did == DCM_DID_VIN) {
        (void)BswVin_Get(entry->data);
    }

    Dcm_TxBuffer[0] = (uint8)(DCM_SID_READ_DATA_BY_IDENTIFIER + 0x40U);
    Dcm_TxBuffer[1] = data[1];
    Dcm_TxBuffer[2] = data[2];
    for (i = 0U; i < entry->length; ++i) {
        Dcm_TxBuffer[3U + i] = entry->data[i];
    }
    Dcm_StartResponse((uint16)(3U + entry->length),
                      DCM_SID_READ_DATA_BY_IDENTIFIER);
}

static void Dcm_ResetAllSecurityAttempts(void)
{
    uint8 i;

    for (i = 0U; i < 4U; ++i) {
        Dcm_SecFailedAttempts[i] = 0U;
        Dcm_SecDelayRemainingMs[i] = 0UL;
        Dcm_SecLockRemainingMs[i] = 0UL;
    }
}

static void Dcm_AdvanceSecurityTimers(void)
{
    uint32 period = (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;
    uint8 i;

    for (i = 1U; i < 4U; ++i) {
        if (Dcm_SecDelayRemainingMs[i] > 0UL) {
            if (Dcm_SecDelayRemainingMs[i] > period) {
                Dcm_SecDelayRemainingMs[i] -= period;
            } else {
                Dcm_SecDelayRemainingMs[i] = 0UL;
            }
        } else if (Dcm_SecLockRemainingMs[i] > 0UL) {
            if (Dcm_SecLockRemainingMs[i] > period) {
                Dcm_SecLockRemainingMs[i] -= period;
            } else {
                Dcm_SecLockRemainingMs[i] = 0UL;
                Dcm_SecFailedAttempts[i] = 0U;
            }
        } else {
            /* 无活动定时器。 */
        }
    }
}

/**
 * @brief  0x27 SecurityAccess（种子/密钥，含失败计数/延时/锁定）。
 */
static void Dcm_HandleSecurityAccess(const uint8 *data, uint16 length)
{
    uint8 subfunction;
    uint8 level;
    boolean seedRequest;
    uint32 key;
    uint32 expected;

    if (length < 2U) {
        Dcm_SendNegative(DCM_SID_SECURITY_ACCESS,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    subfunction = data[1];
    if ((subfunction == 0x01U) || (subfunction == 0x03U) ||
        (subfunction == 0x05U)) {
        seedRequest = TRUE;
        if (subfunction == 0x01U) {
            level = DCM_SECURITY_LEVEL_1;
        } else if (subfunction == 0x03U) {
            level = DCM_SECURITY_LEVEL_2;
        } else {
            level = DCM_SECURITY_LEVEL_3;
        }
    } else if ((subfunction == 0x02U) || (subfunction == 0x04U) ||
               (subfunction == 0x06U)) {
        seedRequest = FALSE;
        if (subfunction == 0x02U) {
            level = DCM_SECURITY_LEVEL_1;
        } else if (subfunction == 0x04U) {
            level = DCM_SECURITY_LEVEL_2;
        } else {
            level = DCM_SECURITY_LEVEL_3;
        }
    } else {
        Dcm_SendNegative(DCM_SID_SECURITY_ACCESS,
                         DCM_NRC_SUBFUNCTION_NOT_SUPPORTED);
        return;
    }

    if (Dcm_SecDelayRemainingMs[level] > 0UL) {
        Dcm_SendNegative(DCM_SID_SECURITY_ACCESS,
                         DCM_NRC_REQUIRED_TIME_DELAY_NOT_EXPIRED);
        return;
    }
    if (Dcm_SecLockRemainingMs[level] > 0UL) {
        Dcm_SendNegative(DCM_SID_SECURITY_ACCESS,
                         DCM_NRC_EXCEEDED_NUMBER_OF_ATTEMPTS);
        return;
    }

    if (seedRequest != FALSE) {
        Dcm_Seed = Dcm_GenerateSeed();
        Dcm_SeedLevel = level;

        Dcm_TxBuffer[0] = (uint8)(DCM_SID_SECURITY_ACCESS + 0x40U);
        Dcm_TxBuffer[1] = subfunction;
        Dcm_EncodeBigEndian(&Dcm_TxBuffer[2], Dcm_Seed, 4U);
        Dcm_StartResponse(6U, DCM_SID_SECURITY_ACCESS);
        return;
    }

    if (length < 6U) {
        Dcm_SendNegative(DCM_SID_SECURITY_ACCESS,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }
    if (Dcm_SeedLevel != level) {
        Dcm_SendNegative(DCM_SID_SECURITY_ACCESS,
                         DCM_NRC_REQUEST_SEQUENCE_ERROR);
        return;
    }

    key = Dcm_ParseBigEndian(&data[2], 4U);
    expected = Dcm_ComputeKey(level, Dcm_Seed);
    if (key != expected) {
        Dcm_SeedLevel = 0U;
        Dcm_Seed = 0UL;
        if (Dcm_SecFailedAttempts[level] < 0xFFU) {
            ++Dcm_SecFailedAttempts[level];
        }
        if (Dcm_SecFailedAttempts[level] >= Dcm_SecMaxAttempts) {
            Dcm_SecDelayRemainingMs[level] = Dcm_SecDelayMs;
            Dcm_SecLockRemainingMs[level] = Dcm_SecLockMs;
            Dcm_SendNegative(DCM_SID_SECURITY_ACCESS,
                             DCM_NRC_EXCEEDED_NUMBER_OF_ATTEMPTS);
        } else {
            Dcm_SendNegative(DCM_SID_SECURITY_ACCESS,
                             DCM_NRC_INVALID_KEY);
        }
        return;
    }

    Dcm_SecurityLevel = level;
    Dcm_SeedLevel = 0U;
    Dcm_Seed = 0UL;
    Dcm_SecFailedAttempts[level] = 0U;
    Dcm_SecDelayRemainingMs[level] = 0UL;
    Dcm_SecLockRemainingMs[level] = 0UL;

    Dcm_TxBuffer[0] = (uint8)(DCM_SID_SECURITY_ACCESS + 0x40U);
    Dcm_TxBuffer[1] = subfunction;
    Dcm_StartResponse(2U, DCM_SID_SECURITY_ACCESS);
}

/**
 * @brief  0x2E WriteDataByIdentifier。
 */
static void Dcm_HandleWriteDataByIdentifier(const uint8 *data, uint16 length)
{
    Dcm_DidType *entry;
    uint16 did;
    uint16 dataLength;
    uint8 i;

    if (length < 4U) {
        Dcm_SendNegative(DCM_SID_WRITE_DATA_BY_IDENTIFIER,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    if ((Dcm_ActiveSession != DCM_EXTENDED_SESSION) &&
        (Dcm_ActiveSession != DCM_PROGRAMMING_SESSION)) {
        Dcm_SendNegative(DCM_SID_WRITE_DATA_BY_IDENTIFIER,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }
    if (Dcm_SecurityLevel < DCM_SECURITY_LEVEL_1) {
        Dcm_SendNegative(DCM_SID_WRITE_DATA_BY_IDENTIFIER,
                         DCM_NRC_SECURITY_ACCESS_DENIED);
        return;
    }

    did = (uint16)(((uint16)data[1] << 8) | (uint16)data[2]);
    entry = Dcm_FindDid(did);
    if ((entry == NULL_PTR) || (entry->writable == FALSE)) {
        Dcm_SendNegative(DCM_SID_WRITE_DATA_BY_IDENTIFIER,
                         DCM_NRC_REQUEST_OUT_OF_RANGE);
        return;
    }

    dataLength = (uint16)(length - 3U);
    if (dataLength != (uint16)entry->length) {
        Dcm_SendNegative(DCM_SID_WRITE_DATA_BY_IDENTIFIER,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    for (i = 0U; i < entry->length; ++i) {
        entry->data[i] = data[3U + i];
    }
    if (did == DCM_DID_VIN) {
        if (BswVin_Set(entry->data) != E_OK) {
            Dcm_SendNegative(DCM_SID_WRITE_DATA_BY_IDENTIFIER,
                             DCM_NRC_REQUEST_OUT_OF_RANGE);
            return;
        }
    }

    Dcm_TxBuffer[0] = (uint8)(DCM_SID_WRITE_DATA_BY_IDENTIFIER + 0x40U);
    Dcm_TxBuffer[1] = data[1];
    Dcm_TxBuffer[2] = data[2];
    Dcm_StartResponse(3U, DCM_SID_WRITE_DATA_BY_IDENTIFIER);
}

/**
 * @brief  0x2F InputOutputControlByIdentifier。
 */
static void Dcm_HandleIoControl(const uint8 *data, uint16 length)
{
    uint16 did;
    uint8 controlOption;

    if (length < 4U) {
        Dcm_SendNegative(DCM_SID_IO_CONTROL_BY_IDENTIFIER,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    if (Dcm_ActiveSession != DCM_EXTENDED_SESSION) {
        Dcm_SendNegative(DCM_SID_IO_CONTROL_BY_IDENTIFIER,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }
    if (Dcm_SecurityLevel < DCM_SECURITY_LEVEL_1) {
        Dcm_SendNegative(DCM_SID_IO_CONTROL_BY_IDENTIFIER,
                         DCM_NRC_SECURITY_ACCESS_DENIED);
        return;
    }

    did = (uint16)(((uint16)data[1] << 8) | (uint16)data[2]);
    if (did != DCM_DID_IO_CONTROL) {
        Dcm_SendNegative(DCM_SID_IO_CONTROL_BY_IDENTIFIER,
                         DCM_NRC_REQUEST_OUT_OF_RANGE);
        return;
    }

    controlOption = data[3];
    switch (controlOption) {
    case 0x00U:     /* returnControlToECU */
    case 0x01U:     /* resetToDefault */
        Dcm_IoControlValue = 0UL;
        break;
    case 0x02U:     /* freezeCurrentState */
        break;
    case 0x03U:     /* shortTermAdjustment */
        if (length < 8U) {
            Dcm_SendNegative(DCM_SID_IO_CONTROL_BY_IDENTIFIER,
                             DCM_NRC_INCORRECT_MESSAGE_LENGTH);
            return;
        }
        Dcm_IoControlValue = Dcm_ParseBigEndian(&data[4], 4U);
        break;
    default:
        Dcm_SendNegative(DCM_SID_IO_CONTROL_BY_IDENTIFIER,
                         DCM_NRC_SUBFUNCTION_NOT_SUPPORTED);
        return;
    }

    Dcm_TxBuffer[0] = (uint8)(DCM_SID_IO_CONTROL_BY_IDENTIFIER + 0x40U);
    Dcm_TxBuffer[1] = data[1];
    Dcm_TxBuffer[2] = data[2];
    Dcm_TxBuffer[3] = controlOption;
    Dcm_EncodeBigEndian(&Dcm_TxBuffer[4], Dcm_IoControlValue, 4U);
    Dcm_StartResponse(8U, DCM_SID_IO_CONTROL_BY_IDENTIFIER);
}

/**
 * @brief  0x31 RoutineControl。
 */
static void Dcm_HandleRoutineControl(const uint8 *data, uint16 length)
{
    uint8 subfunction;
    uint8 subfunctionRaw;
    uint16 routineId;
    uint32 address;
    uint32 size;

    if (length < 4U) {
        Dcm_SendNegative(DCM_SID_ROUTINE_CONTROL,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    subfunctionRaw = data[1];
    subfunction = (uint8)(subfunctionRaw & 0x7FU);
    if ((subfunction < 0x01U) || (subfunction > 0x03U)) {
        Dcm_SendNegative(DCM_SID_ROUTINE_CONTROL,
                         DCM_NRC_SUBFUNCTION_NOT_SUPPORTED);
        return;
    }

    routineId = (uint16)(((uint16)data[2] << 8) | (uint16)data[3]);

    switch (routineId) {
    case DCM_ROUTINE_ERASE_MEMORY:
        if (Dcm_ActiveSession != DCM_PROGRAMMING_SESSION) {
            Dcm_SendNegative(DCM_SID_ROUTINE_CONTROL,
                             DCM_NRC_CONDITIONS_NOT_CORRECT);
            return;
        }
        if (Dcm_SecurityLevel < DCM_SECURITY_LEVEL_2) {
            Dcm_SendNegative(DCM_SID_ROUTINE_CONTROL,
                             DCM_NRC_SECURITY_ACCESS_DENIED);
            return;
        }
        if (subfunction == 0x01U) {
            if (length < 12U) {
                Dcm_SendNegative(DCM_SID_ROUTINE_CONTROL,
                                 DCM_NRC_INCORRECT_MESSAGE_LENGTH);
                return;
            }
            address = Dcm_ParseBigEndian(&data[4], 4U);
            size = Dcm_ParseBigEndian(&data[8], 4U);
            if ((size == 0UL) || ((address + size) < address)) {
                Dcm_SendNegative(DCM_SID_ROUTINE_CONTROL,
                                 DCM_NRC_REQUEST_OUT_OF_RANGE);
                return;
            }
            if (Vbl_MemoryMemDataErase(address, size) != E_OK) {
                Dcm_SendNegative(DCM_SID_ROUTINE_CONTROL,
                                 DCM_NRC_CONDITIONS_NOT_CORRECT);
                return;
            }
        }
        break;

    case DCM_ROUTINE_CHECK_PRECONDITIONS:
        if ((Dcm_ActiveSession != DCM_EXTENDED_SESSION) &&
            (Dcm_ActiveSession != DCM_PROGRAMMING_SESSION)) {
            Dcm_SendNegative(DCM_SID_ROUTINE_CONTROL,
                             DCM_NRC_CONDITIONS_NOT_CORRECT);
            return;
        }
        break;

    default:
        Dcm_SendNegative(DCM_SID_ROUTINE_CONTROL,
                         DCM_NRC_REQUEST_OUT_OF_RANGE);
        return;
    }

    if (Dcm_SuppressPositive(subfunctionRaw) == FALSE) {
        Dcm_TxBuffer[0] = (uint8)(DCM_SID_ROUTINE_CONTROL + 0x40U);
        Dcm_TxBuffer[1] = subfunction;
        Dcm_TxBuffer[2] = data[2];
        Dcm_TxBuffer[3] = data[3];
        Dcm_TxBuffer[4] = 0x00U;    /* 例程状态：成功 */
        Dcm_StartResponse(5U, DCM_SID_ROUTINE_CONTROL);
    }
}

/**
 * @brief  0x34 RequestDownload。
 */
static void Dcm_HandleRequestDownload(const uint8 *data, uint16 length)
{
    uint8 dataFormat;
    uint8 addressLength;
    uint8 sizeLength;
    uint32 address;
    uint32 size;

    if (length < 4U) {
        Dcm_SendNegative(DCM_SID_REQUEST_DOWNLOAD,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }
    if (Dcm_ActiveSession != DCM_PROGRAMMING_SESSION) {
        Dcm_SendNegative(DCM_SID_REQUEST_DOWNLOAD,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }
    if (Dcm_SecurityLevel < DCM_SECURITY_LEVEL_2) {
        Dcm_SendNegative(DCM_SID_REQUEST_DOWNLOAD,
                         DCM_NRC_SECURITY_ACCESS_DENIED);
        return;
    }
    if (Dcm_DownloadActive == TRUE) {
        Dcm_SendNegative(DCM_SID_REQUEST_DOWNLOAD,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }

    dataFormat = data[1];
    addressLength = (uint8)(data[2] & 0x0FU);
    sizeLength = (uint8)((data[2] >> 4) & 0x0FU);
    if ((dataFormat != 0x00U) || (addressLength == 0U) || (addressLength > 4U) ||
        (sizeLength == 0U) || (sizeLength > 4U)) {
        Dcm_SendNegative(DCM_SID_REQUEST_DOWNLOAD,
                         DCM_NRC_REQUEST_OUT_OF_RANGE);
        return;
    }
    if (length < (uint16)(3U + addressLength + sizeLength)) {
        Dcm_SendNegative(DCM_SID_REQUEST_DOWNLOAD,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    address = Dcm_ParseBigEndian(&data[3], addressLength);
    size = Dcm_ParseBigEndian(&data[3U + addressLength], sizeLength);
    if ((size == 0UL) || ((address + size) < address)) {
        Dcm_SendNegative(DCM_SID_REQUEST_DOWNLOAD,
                         DCM_NRC_REQUEST_OUT_OF_RANGE);
        return;
    }

    Dcm_DownloadAddress = address;
    Dcm_DownloadSize = size;
    Dcm_DownloadReceived = 0UL;
    Dcm_BlockCounter = 1U;
    Dcm_DownloadActive = TRUE;

    Dcm_TxBuffer[0] = (uint8)(DCM_SID_REQUEST_DOWNLOAD + 0x40U);
    Dcm_TxBuffer[1] = 0x20U;    /* maxNumberOfBlockLength 占 4 字节 */
    Dcm_EncodeBigEndian(&Dcm_TxBuffer[2], DCM_MAX_BLOCK_LENGTH, 4U);
    Dcm_StartResponse(6U, DCM_SID_REQUEST_DOWNLOAD);
}

/**
 * @brief  0x36 TransferData。
 */
static void Dcm_HandleTransferData(const uint8 *data, uint16 length)
{
    uint8 blockSequence;
    uint16 dataLength;

    if (length < 2U) {
        Dcm_SendNegative(DCM_SID_TRANSFER_DATA,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }
    if (Dcm_DownloadActive == FALSE) {
        Dcm_SendNegative(DCM_SID_TRANSFER_DATA,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }

    blockSequence = data[1];
    if (blockSequence != Dcm_BlockCounter) {
        Dcm_SendNegative(DCM_SID_TRANSFER_DATA,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }

    dataLength = (uint16)(length - 2U);
    if ((dataLength == 0U) || (dataLength > DCM_MAX_TRANSFER_SIZE)) {
        Dcm_SendNegative(DCM_SID_TRANSFER_DATA,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }
    if ((Dcm_DownloadSize - Dcm_DownloadReceived) < (uint32)dataLength) {
        Dcm_SendNegative(DCM_SID_TRANSFER_DATA,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }

    if (Vbl_MemoryMemDataWrite(Dcm_DownloadAddress + Dcm_DownloadReceived,
                              &data[2], (uint32)dataLength) != E_OK) {
        Dcm_SendNegative(DCM_SID_TRANSFER_DATA,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }

    Dcm_DownloadReceived += (uint32)dataLength;
    Dcm_BlockCounter = (uint8)(Dcm_BlockCounter + 1U);

    Dcm_TxBuffer[0] = (uint8)(DCM_SID_TRANSFER_DATA + 0x40U);
    Dcm_TxBuffer[1] = blockSequence;
    Dcm_StartResponse(2U, DCM_SID_TRANSFER_DATA);
}

/**
 * @brief  0x37 RequestTransferExit。
 */
static void Dcm_HandleRequestTransferExit(const uint8 *data, uint16 length)
{
    (void)data;

    if (length < 1U) {
        Dcm_SendNegative(DCM_SID_REQUEST_TRANSFER_EXIT,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }
    if (Dcm_DownloadActive == FALSE) {
        Dcm_SendNegative(DCM_SID_REQUEST_TRANSFER_EXIT,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }
    if (Dcm_DownloadReceived != Dcm_DownloadSize) {
        Dcm_SendNegative(DCM_SID_REQUEST_TRANSFER_EXIT,
                         DCM_NRC_CONDITIONS_NOT_CORRECT);
        return;
    }

    Dcm_ResetDownload();

    Dcm_TxBuffer[0] = (uint8)(DCM_SID_REQUEST_TRANSFER_EXIT + 0x40U);
    Dcm_StartResponse(1U, DCM_SID_REQUEST_TRANSFER_EXIT);
}

/**
 * @brief  0x3E TesterPresent。
 */
static void Dcm_HandleTesterPresent(const uint8 *data, uint16 length)
{
    uint8 subfunction;

    if (length < 2U) {
        Dcm_SendNegative(DCM_SID_TESTER_PRESENT,
                         DCM_NRC_INCORRECT_MESSAGE_LENGTH);
        return;
    }

    subfunction = data[1];
    if ((subfunction & 0x7FU) != 0x00U) {
        Dcm_SendNegative(DCM_SID_TESTER_PRESENT,
                         DCM_NRC_SUBFUNCTION_NOT_SUPPORTED);
        return;
    }

    Dcm_S3Timer = 0U;

    if (Dcm_SuppressPositive(subfunction) == FALSE) {
        Dcm_TxBuffer[0] = (uint8)(DCM_SID_TESTER_PRESENT + 0x40U);
        Dcm_TxBuffer[1] = 0x00U;
        Dcm_StartResponse(2U, DCM_SID_TESTER_PRESENT);
    }
}

/**
 * @brief  按 SID 分发诊断请求。
 */
static void Dcm_ProcessRequest(const uint8 *data, uint16 length)
{
    switch (data[0]) {
    case DCM_SID_DIAGNOSTIC_SESSION_CONTROL:
        Dcm_HandleSessionControl(data, length);
        break;
    case DCM_SID_ECU_RESET:
        Dcm_HandleEcuReset(data, length);
        break;
    case DCM_SID_READ_DTC_INFORMATION:
        Dcm_HandleReadDtcInformation(data, length);
        break;
    case DCM_SID_READ_DATA_BY_IDENTIFIER:
        Dcm_HandleReadDataByIdentifier(data, length);
        break;
    case DCM_SID_SECURITY_ACCESS:
        Dcm_HandleSecurityAccess(data, length);
        break;
    case DCM_SID_WRITE_DATA_BY_IDENTIFIER:
        Dcm_HandleWriteDataByIdentifier(data, length);
        break;
    case DCM_SID_IO_CONTROL_BY_IDENTIFIER:
        Dcm_HandleIoControl(data, length);
        break;
    case DCM_SID_ROUTINE_CONTROL:
        Dcm_HandleRoutineControl(data, length);
        break;
    case DCM_SID_REQUEST_DOWNLOAD:
        Dcm_HandleRequestDownload(data, length);
        break;
    case DCM_SID_TRANSFER_DATA:
        Dcm_HandleTransferData(data, length);
        break;
    case DCM_SID_REQUEST_TRANSFER_EXIT:
        Dcm_HandleRequestTransferExit(data, length);
        break;
    case DCM_SID_TESTER_PRESENT:
        Dcm_HandleTesterPresent(data, length);
        break;
    default:
        Dcm_SendNegative(data[0], DCM_NRC_SERVICE_NOT_SUPPORTED);
        break;
    }
}

/**
 * @brief  HAL 复位钩子：目标板复位 MCU，主机为空实现。
 */
#if defined(__GNUC__)
__attribute__((weak))
#endif
void Dcm_Hal_Reset(void)
{
    /* 目标板在此执行 MCU 复位。 */
}

void Dcm_Init(void)
{
    uint8 i;
    uint8 j;
    uint16 k;

    Dcm_Initialized = FALSE;

    for (i = 0U; i < DCM_NUM_DIDS; ++i) {
        Dcm_Dids[i].did = 0U;
        Dcm_Dids[i].length = 0U;
        Dcm_Dids[i].writable = FALSE;
        for (j = 0U; j < DCM_DID_MAX_DATA; ++j) {
            Dcm_Dids[i].data[j] = 0U;
        }
    }

    Dcm_Dids[0].did = DCM_DID_ACTIVE_SESSION;
    Dcm_Dids[0].length = 1U;
    Dcm_Dids[0].data[0] = DCM_DEFAULT_SESSION;

    Dcm_Dids[1].did = DCM_DID_VIN;
    Dcm_Dids[1].length = 17U;
    Dcm_Dids[1].writable = TRUE;
    for (i = 0U; i < 17U; ++i) {
        Dcm_Dids[1].data[i] = Dcm_DefaultVin[i];
    }

    Dcm_Dids[2].did = DCM_DID_SPARE_PART_NUMBER;
    Dcm_Dids[2].length = 10U;
    for (i = 0U; i < 10U; ++i) {
        Dcm_Dids[2].data[i] = Dcm_DefaultSparePart[i];
    }

    Dcm_Dids[3].did = DCM_DID_SW_VERSION;
    Dcm_Dids[3].length = 4U;
    Dcm_Dids[3].data[0] = SMARTCAROS_SW_MAJOR_VERSION;
    Dcm_Dids[3].data[1] = SMARTCAROS_SW_MINOR_VERSION;
    Dcm_Dids[3].data[2] = SMARTCAROS_SW_PATCH_VERSION;
    Dcm_Dids[3].data[3] = 0x00U;

    Dcm_TxPending = FALSE;
    Dcm_PendingNrcSent = FALSE;
    Dcm_ServicePending = FALSE;
    Dcm_CompletingPending = FALSE;
    Dcm_RequestSource = 0U;
    Dcm_PendingSource = 0U;
    Dcm_TxSource = 0U;
    Dcm_P2Timer = 0U;
    Dcm_P2StarTimer = 0U;
    Dcm_PendingSid = 0U;
    Dcm_TxLength = 0U;
    Dcm_LastResponseLength = 0U;
    for (k = 0U; k < DCM_MAX_RESPONSE_LENGTH; ++k) {
        Dcm_LastResponse[k] = 0U;
    }
    Dcm_ResetRequested = FALSE;
    Dcm_ComMRequested = FALSE;
    Dcm_SeedState = 0x12345678UL;
    Dcm_IoControlValue = 0UL;
    Dcm_SecMaxAttempts = 3U;
    Dcm_SecDelayMs = 1000UL;
    Dcm_SecLockMs = 5000UL;
    Dcm_SecResetOnSession = FALSE;
    Dcm_ResetAllSecurityAttempts();
    (void)BswVin_ResetDefault();
    if (Dcm_Dids[1].did == DCM_DID_VIN) {
        (void)BswVin_Get(Dcm_Dids[1].data);
    }
    Dcm_ResetState();

    Dcm_Initialized = TRUE;
}

void Dcm_DeInit(void)
{
    Dcm_Initialized = FALSE;
    Dcm_TxPending = FALSE;
    Dcm_PendingNrcSent = FALSE;
    Dcm_ServicePending = FALSE;
    Dcm_CompletingPending = FALSE;
    Dcm_RequestSource = 0U;
    Dcm_PendingSource = 0U;
    Dcm_TxSource = 0U;
    Dcm_LastResponseLength = 0U;
    Dcm_ResetState();
}

void Dcm_MainFunction(void)
{
    uint32 period = (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;

    if (Dcm_Initialized == FALSE) {
        return;
    }

    Dcm_AdvanceSecurityTimers();

    /* 服务待处理：P2 到点发送 0x78，失败重试，P2* 超时放弃并上报错误。 */
    if (Dcm_ServicePending == TRUE) {
        if (Dcm_PendingNrcSent == FALSE) {
            Dcm_P2Timer += period;
            if (Dcm_P2Timer >= DCM_P2_TIMEOUT_MS) {
                Dcm_PendingNrc[0] = DCM_SID_NEGATIVE_RESPONSE;
                Dcm_PendingNrc[1] = Dcm_PendingSid;
                Dcm_PendingNrc[2] = DCM_NRC_RESPONSE_PENDING;
                if (Dcm_TransmitBuffer(Dcm_PendingNrc, 3U,
                                       Dcm_PendingSource) == E_OK) {
                    Dcm_SaveLastResponse(Dcm_PendingNrc, 3U);
                    Dcm_PendingNrcSent = TRUE;
                    Dcm_P2StarTimer = 0U;
                } else {
                    Dcm_P2StarTimer += period;
                    if (Dcm_P2StarTimer >= DCM_P2_STAR_TIMEOUT_MS) {
                        Dcm_ServicePending = FALSE;
                        Dcm_PendingNrcSent = FALSE;
                        Dcm_P2Timer = 0U;
                        Dcm_P2StarTimer = 0U;
                        BSW_DET_REPORT(BSW_MODULE_ID_DCM,
                                       BSW_API_MAIN_FUNCTION, BSW_E_INTERNAL);
                    }
                }
            }
        } else {
            Dcm_P2StarTimer += period;
            if (Dcm_P2StarTimer >= DCM_P2_STAR_TIMEOUT_MS) {
                Dcm_ServicePending = FALSE;
                Dcm_PendingNrcSent = FALSE;
                Dcm_P2Timer = 0U;
                Dcm_P2StarTimer = 0U;
                BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_MAIN_FUNCTION,
                               BSW_E_INTERNAL);
            }
        }
    } else if (Dcm_TxPending == TRUE) {
        /* P2/P2*：响应发送失败时重试，超过 P2 发送 0x78，超过 P2* 放弃。 */
        Dcm_P2Timer += period;

        if (Dcm_TransmitBuffer(Dcm_TxBuffer, Dcm_TxLength,
                               Dcm_TxSource) == E_OK) {
            Dcm_TxPending = FALSE;
            Dcm_PendingNrcSent = FALSE;
            Dcm_P2Timer = 0U;
            Dcm_P2StarTimer = 0U;
        } else if (Dcm_PendingNrcSent == FALSE) {
            if (Dcm_P2Timer >= DCM_P2_TIMEOUT_MS) {
                Dcm_PendingNrc[0] = DCM_SID_NEGATIVE_RESPONSE;
                Dcm_PendingNrc[1] = Dcm_PendingSid;
                Dcm_PendingNrc[2] = DCM_NRC_RESPONSE_PENDING;
                if (Dcm_TransmitBuffer(Dcm_PendingNrc, 3U,
                                       Dcm_TxSource) == E_OK) {
                    Dcm_SaveLastResponse(Dcm_PendingNrc, 3U);
                    Dcm_PendingNrcSent = TRUE;
                    Dcm_P2StarTimer = 0U;
                } else {
                    Dcm_P2StarTimer += period;
                    if (Dcm_P2StarTimer >= DCM_P2_STAR_TIMEOUT_MS) {
                        Dcm_TxPending = FALSE;
                        Dcm_PendingNrcSent = FALSE;
                        Dcm_P2Timer = 0U;
                        Dcm_P2StarTimer = 0U;
                        BSW_DET_REPORT(BSW_MODULE_ID_DCM,
                                       BSW_API_MAIN_FUNCTION, BSW_E_INTERNAL);
                    }
                }
            }
        } else {
            Dcm_P2StarTimer += period;
            if (Dcm_P2StarTimer >= DCM_P2_STAR_TIMEOUT_MS) {
                Dcm_TxPending = FALSE;
                Dcm_PendingNrcSent = FALSE;
                Dcm_P2Timer = 0U;
                Dcm_P2StarTimer = 0U;
                BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_MAIN_FUNCTION,
                               BSW_E_INTERNAL);
            }
        }
    } else {
        /* 无待发送响应。 */
    }

    /* ECUReset：响应提交后执行复位（无传输层时也允许复位）。 */
    if ((Dcm_ResetRequested == TRUE) && (Dcm_ServicePending == FALSE)) {
        Dcm_ResetRequested = FALSE;
        Dcm_UpdateComMForSession(FALSE);
        Dcm_ResetState();
        Dcm_Hal_Reset();
    }

    /* S3：5 秒内无请求则回到默认会话并撤销安全访问。 */
    if ((Dcm_ActiveSession != DCM_DEFAULT_SESSION) ||
        (Dcm_SecurityLevel != DCM_SECURITY_LEVEL_NONE) ||
        (Dcm_SeedLevel != 0U)) {
        Dcm_S3Timer += period;
        if (Dcm_S3Timer >= DCM_S3_TIMEOUT_MS) {
            Dcm_UpdateComMForSession(FALSE);
            Dcm_ResetState();
        }
    }
}

void Dcm_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint16 i;
    uint16 length;

    (void)RxPduId;

    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_UNINIT);
        return;
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if ((PduInfoPtr->SduLength == 0U) ||
        (PduInfoPtr->SduLength > DCM_MAX_REQUEST_LENGTH)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_LENGTH);
        return;
    }

    length = PduInfoPtr->SduLength;
    for (i = 0U; i < length; ++i) {
        Dcm_RequestBuffer[i] = PduInfoPtr->SduDataPtr[i];
    }

    Dcm_RequestSource = RxPduId;
    Dcm_S3Timer = 0U;
    Dcm_ProcessRequest(Dcm_RequestBuffer, length);
}

Std_ReturnType Dcm_SetActiveSession(uint8 session)
{
    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((session != DCM_DEFAULT_SESSION) &&
        (session != DCM_PROGRAMMING_SESSION) &&
        (session != DCM_EXTENDED_SESSION) &&
        (session != DCM_SAFETY_SYSTEM_SESSION)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    Dcm_SecurityLevel = DCM_SECURITY_LEVEL_NONE;
    Dcm_SeedLevel = 0U;
    Dcm_Seed = 0UL;
    Dcm_ResetDownload();

    Dcm_ActiveSession = session;
    Dcm_Dids[0].data[0] = session;
    Dcm_S3Timer = 0U;
    if (Dcm_SecResetOnSession != FALSE) {
        Dcm_ResetAllSecurityAttempts();
    }
    Dcm_UpdateComMForSession((session != DCM_DEFAULT_SESSION) ? TRUE : FALSE);

    return E_OK;
}

uint8 Dcm_GetActiveSession(void)
{
    return Dcm_ActiveSession;
}

Std_ReturnType Dcm_GetSecurityLevel(uint8 *level)
{
    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (level == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *level = Dcm_SecurityLevel;
    return E_OK;
}

void Dcm_TxConfirmation(PduIdType TxPduId, Std_ReturnType Result)
{
    (void)TxPduId;

    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_TX_CONFIRMATION,
                       BSW_E_PARAM_UNINIT);
        return;
    }
    if (Result == E_OK) {
        Dcm_TxPending = FALSE;
        Dcm_PendingNrcSent = FALSE;
        Dcm_P2Timer = 0U;
        Dcm_P2StarTimer = 0U;
    } else if ((Dcm_ServicePending == TRUE) &&
               (Dcm_PendingNrcSent == TRUE)) {
        Dcm_PendingNrcSent = FALSE;
    } else {
        Dcm_TxPending = TRUE;
    }
}

Std_ReturnType Dcm_RequestPending(uint8 sid)
{
    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_RECEIVE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Dcm_ServicePending = TRUE;
    Dcm_PendingSid = sid;
    Dcm_PendingSource = Dcm_RequestSource;
    Dcm_PendingNrcSent = FALSE;
    Dcm_TxPending = FALSE;
    Dcm_P2Timer = 0U;
    Dcm_P2StarTimer = 0U;
    return E_OK;
}

void Dcm_CompletePending(const uint8 *response, uint16 length)
{
    uint16 i;
    PduIdType savedSource;

    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_RECEIVE,
                       BSW_E_PARAM_UNINIT);
        return;
    }
    if ((response == NULL_PTR) || (length == 0U) ||
        (length > DCM_MAX_RESPONSE_LENGTH)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (Dcm_ServicePending == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_RECEIVE,
                       BSW_E_PARAM_STATE);
        return;
    }
    for (i = 0U; i < length; ++i) {
        Dcm_TxBuffer[i] = response[i];
    }
    savedSource = Dcm_RequestSource;
    Dcm_RequestSource = Dcm_PendingSource;
    Dcm_CompletingPending = TRUE;
    Dcm_StartResponse(length, Dcm_PendingSid);
    Dcm_CompletingPending = FALSE;
    Dcm_RequestSource = savedSource;
}

boolean Dcm_IsResponsePending(void)
{
    return Dcm_ServicePending;
}

Std_ReturnType Dcm_GetLastResponse(uint8 *buffer, uint16 *length)
{
    uint16 i;

    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((buffer == NULL_PTR) || (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < Dcm_LastResponseLength; ++i) {
        buffer[i] = Dcm_LastResponse[i];
    }
    *length = Dcm_LastResponseLength;
    return E_OK;
}

boolean Dcm_IsTxPending(void)
{
    return ((Dcm_TxPending != FALSE) || (Dcm_ServicePending != FALSE))
               ? TRUE
               : FALSE;
}

Std_ReturnType Dcm_SetSecurityAttemptLimits(uint8 MaxAttempts, uint32 DelayMs,
                                            uint32 LockMs)
{
    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((MaxAttempts == 0U) || (MaxAttempts > 10U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if ((DelayMs == 0UL) && (LockMs == 0UL)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    Dcm_SecMaxAttempts = MaxAttempts;
    Dcm_SecDelayMs = DelayMs;
    Dcm_SecLockMs = LockMs;
    return E_OK;
}

Std_ReturnType Dcm_SetSecurityResetOnSession(boolean Enable)
{
    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Dcm_SecResetOnSession = Enable;
    return E_OK;
}

Std_ReturnType Dcm_GetSecurityLockState(uint8 Level, uint8 *FailedAttempts,
                                        uint32 *DelayRemainingMs,
                                        uint32 *LockRemainingMs)
{
    if (Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((Level < DCM_SECURITY_LEVEL_1) ||
        (Level > DCM_SECURITY_LEVEL_3)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((FailedAttempts == NULL_PTR) || (DelayRemainingMs == NULL_PTR) ||
        (LockRemainingMs == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *FailedAttempts = Dcm_SecFailedAttempts[Level];
    *DelayRemainingMs = Dcm_SecDelayRemainingMs[Level];
    *LockRemainingMs = Dcm_SecLockRemainingMs[Level];
    return E_OK;
}

void Dcm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DCM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_DCM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
