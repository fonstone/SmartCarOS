/**
 * @file    J1939Dcm.c
 * @brief   J1939Dcm 实现：DM1/DM2 分帧组包、DM3/DM11 清除、DM12 与请求处理。
 */

#include "J1939Dcm.h"
#include "Dem.h"
#include "PduR.h"
#include "Bsw_Vin.h"
#include "Det.h"

#define J1939DCM_FRAME_LENGTH           ((uint16)8U)
#define J1939DCM_TX_PDU_ID              ((PduIdType)0x0D01U)
#define J1939DCM_BROADCAST_PERIOD_MS    ((uint32)1000U)
#define J1939DCM_DTC_SIZE               ((uint8)4U)
#define J1939DCM_FRAME_PAD              ((uint8)0xFFU)
#define J1939DCM_SPN_MASK               ((uint32)0x0007FFFFUL)
#define J1939DCM_FMI_MASK               ((uint32)0x0000001FUL)
#define J1939DCM_DM12_TX_ID             ((uint32)0x00FEDCUL)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8   J1939Dcm_TxBuffer[J1939DCM_FRAME_LENGTH];
static uint8   J1939Dcm_LastFrame[J1939DCM_FRAME_LENGTH];
static uint8   J1939Dcm_LastFrameLength;
static uint32  J1939Dcm_CycleTimer;
static uint32  J1939Dcm_BroadcastPeriod;
static J1939Dcm_StatisticsType J1939Dcm_Statistics;
static J1939Dcm_DeviceIdType J1939Dcm_DeviceId;
static uint8   J1939Dcm_Dm11Mode;
static boolean J1939Dcm_Dm12MultiFrame;
static boolean J1939Dcm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define J1939DCM_WEAK   __attribute__((weak))
#else
#define J1939DCM_WEAK
#endif

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

J1939DCM_WEAK Std_ReturnType J1939Dcm_Hal_Transmit(PduIdType TxPduId,
                                                    const PduInfoType *PduInfoPtr)
{
    (void)TxPduId;
    (void)PduInfoPtr;
    return E_OK;
}

/**
 * @brief  判断 DTC 状态是否匹配 DM1（当前）或 DM2（历史）。
 */
static boolean J1939Dcm_DtcMatches(uint8 status, boolean previouslyActive)
{
    if (previouslyActive == TRUE) {
        if (((status & DEM_STATUS_CONFIRMED_DTC) != 0U) &&
            ((status & DEM_STATUS_TEST_FAILED) == 0U)) {
            return TRUE;
        }
    } else if ((status & DEM_STATUS_TEST_FAILED) != 0U) {
        return TRUE;
    }
    return FALSE;
}

/**
 * @brief  按 J1939 格式把 DTC 编码到 4 字节（SPN 19 bit / FMI 5 bit）。
 */
static void J1939Dcm_EncodeDtc(uint8 *buffer, uint32 dtc)
{
    uint32 spn = (dtc >> 8) & J1939DCM_SPN_MASK;
    uint32 fmi = dtc & J1939DCM_FMI_MASK;

    buffer[0] = (uint8)(spn & 0xFFUL);
    buffer[1] = (uint8)((spn >> 8) & 0xFFUL);
    buffer[2] = (uint8)((((spn >> 16) & 0x07UL) << 5) | fmi);
    buffer[3] = 0x00U;  /* OC = 0，CM = 0 */
}

/**
 * @brief  组单个 DTC 的 8 字节 DM 帧。
 */
static void J1939Dcm_BuildSingleFrame(uint8 *buffer, uint32 dtc,
                                      boolean previouslyActive)
{
    uint8 i;

    for (i = 0U; i < (uint8)J1939DCM_FRAME_LENGTH; ++i) {
        buffer[i] = J1939DCM_FRAME_PAD;
    }
    if (previouslyActive == TRUE) {
        buffer[0] = J1939DCM_LAMP_AWL_ON;
    } else {
        buffer[0] = (uint8)(J1939DCM_LAMP_MIL_ON | J1939DCM_LAMP_AWL_ON);
    }
    buffer[1] = 0x00U;
    J1939Dcm_EncodeDtc(&buffer[2], dtc);
}

/**
 * @brief  发送当前 8 字节广播缓冲并记录最近帧。
 */
static Std_ReturnType J1939Dcm_SendFrame(uint8 *buffer)
{
    PduInfoType info;
    uint8 i;
    Std_ReturnType ret;

    info.SduDataPtr = buffer;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = J1939DCM_FRAME_LENGTH;
    ret = J1939Dcm_Transmit(J1939DCM_TX_PDU_ID, &info);
    if (ret == E_OK) {
        ++J1939Dcm_Statistics.TxFrames;
        for (i = 0U; i < (uint8)J1939DCM_FRAME_LENGTH; ++i) {
            J1939Dcm_LastFrame[i] = buffer[i];
        }
        J1939Dcm_LastFrameLength = (uint8)J1939DCM_FRAME_LENGTH;
    }
    return ret;
}

/**
 * @brief  发送所有匹配的 DM1/DM2 DTC；无 DTC 时发送空帧。
 */
static void J1939Dcm_SendDtcFrames(boolean previouslyActive)
{
    uint8 frame[J1939DCM_FRAME_LENGTH];
    uint8 i;
    uint8 status;
    uint32 dtc;
    uint8 matched = 0U;

    for (i = 0U; i < (uint8)DEM_NUM_DTC; ++i) {
        if ((Dem_GetDTCByIndex(i, &dtc, &status) == E_OK) &&
            (J1939Dcm_DtcMatches(status, previouslyActive) == TRUE)) {
            J1939Dcm_BuildSingleFrame(frame, dtc, previouslyActive);
            if (J1939Dcm_SendFrame(frame) == E_OK) {
                if (previouslyActive == TRUE) {
                    ++J1939Dcm_Statistics.Dm2Frames;
                } else {
                    ++J1939Dcm_Statistics.Dm1Frames;
                }
            }
            ++matched;
        }
    }

    if (matched == 0U) {
        for (i = 0U; i < (uint8)J1939DCM_FRAME_LENGTH; ++i) {
            frame[i] = J1939DCM_FRAME_PAD;
        }
        frame[0] = 0x00U;
        frame[1] = 0x00U;
        if (J1939Dcm_SendFrame(frame) == E_OK) {
            if (previouslyActive == TRUE) {
                ++J1939Dcm_Statistics.Dm2Frames;
            } else {
                ++J1939Dcm_Statistics.Dm1Frames;
            }
        }
    }
}

/**
 * @brief  通过 TP.CM/RTS + CTS + DATA + EndOfMsgAck 发送 DM12 完整设备标识。
 */
static void J1939Dcm_SendDm12MultiFrame(void)
{
    uint8 payload[32];
    uint8 frame[J1939DCM_FRAME_LENGTH];
    uint8 i;
    uint8 packetCount;
    uint8 packet;
    uint8 offset;

    for (i = 0U; i < (uint8)sizeof(payload); ++i) {
        payload[i] = J1939DCM_FRAME_PAD;
    }
    for (i = 0U; i < 17U; ++i) {
        payload[i] = J1939Dcm_DeviceId.Vin[i];
    }
    for (i = 0U; i < 4U; ++i) {
        payload[17U + i] = J1939Dcm_DeviceId.SwVersion[i];
        payload[21U + i] = J1939Dcm_DeviceId.HwVersion[i];
        payload[25U + i] = J1939Dcm_DeviceId.EcuId[i];
    }
    payload[29] = 0xFFU;
    payload[30] = 0xFFU;
    payload[31] = 0xFFU;
    packetCount = (uint8)((sizeof(payload) + 6U) / 7U);

    /* TP.CM RTS: 0x10, size LSB/MSB, packets, max packets, PGN LSB.. */
    frame[0] = 0x10U;
    frame[1] = (uint8)(sizeof(payload) & 0xFFU);
    frame[2] = (uint8)((sizeof(payload) >> 8U) & 0xFFU);
    frame[3] = packetCount;
    frame[4] = 0xFFU;
    frame[5] = 0xDCU;
    frame[6] = 0xFEU;
    frame[7] = 0x00U;
    (void)J1939Dcm_SendFrame(frame);

    /* TP.CM CTS: 0x11, packets, next packet number, reserved, PGN */
    frame[0] = 0x11U;
    frame[1] = packetCount;
    frame[2] = 0x01U;
    frame[3] = 0xFFU;
    frame[4] = 0xFFU;
    frame[5] = 0xDCU;
    frame[6] = 0xFEU;
    frame[7] = 0x00U;
    (void)J1939Dcm_SendFrame(frame);

    offset = 0U;
    for (packet = 1U; packet <= packetCount; ++packet) {
        frame[0] = (uint8)(0x20U + packet);
        for (i = 0U; i < 7U; ++i) {
            frame[1U + i] = (offset < (uint8)sizeof(payload))
                                ? payload[offset] : J1939DCM_FRAME_PAD;
            ++offset;
        }
        (void)J1939Dcm_SendFrame(frame);
    }

    /* TP.CM EndOfMsgAck (0x13) */
    frame[0] = 0x13U;
    frame[1] = (uint8)(sizeof(payload) & 0xFFU);
    frame[2] = (uint8)((sizeof(payload) >> 8U) & 0xFFU);
    frame[3] = packetCount;
    frame[4] = 0xFFU;
    frame[5] = 0xDCU;
    frame[6] = 0xFEU;
    frame[7] = 0x00U;
    if (J1939Dcm_SendFrame(frame) == E_OK) {
        ++J1939Dcm_Statistics.Dm12Responses;
    }
}

/**
 * @brief  组并发 DM12 器件标识响应帧。
 */
static void J1939Dcm_SendDm12(void)
{
    uint8 frame[J1939DCM_FRAME_LENGTH];
    uint8 i;

    if (J1939Dcm_Dm12MultiFrame != FALSE) {
        J1939Dcm_SendDm12MultiFrame();
        return;
    }
    for (i = 0U; i < (uint8)J1939DCM_FRAME_LENGTH; ++i) {
        frame[i] = J1939DCM_FRAME_PAD;
    }
    frame[0] = J1939Dcm_DeviceId.SwVersion[0];
    frame[1] = J1939Dcm_DeviceId.SwVersion[1];
    frame[2] = J1939Dcm_DeviceId.SwVersion[2];
    frame[3] = (uint8)(SMARTCAROS_VENDOR_ID & 0xFFU);
    frame[4] = (uint8)((SMARTCAROS_VENDOR_ID >> 8U) & 0xFFU);
    frame[5] = (uint8)((J1939DCM_DM12_TX_ID >> 8U) & 0xFFU);
    frame[6] = (uint8)(J1939DCM_DM12_TX_ID & 0xFFU);
    frame[7] = 0x01U;
    if (J1939Dcm_SendFrame(frame) == E_OK) {
        ++J1939Dcm_Statistics.Dm12Responses;
    }
}

static void J1939Dcm_InitDeviceId(void)
{
    uint8 i;

    (void)BswVin_Get(J1939Dcm_DeviceId.Vin);
    J1939Dcm_DeviceId.SwVersion[0] = SMARTCAROS_SW_MAJOR_VERSION;
    J1939Dcm_DeviceId.SwVersion[1] = SMARTCAROS_SW_MINOR_VERSION;
    J1939Dcm_DeviceId.SwVersion[2] = SMARTCAROS_SW_PATCH_VERSION;
    J1939Dcm_DeviceId.SwVersion[3] = 0U;
    J1939Dcm_DeviceId.HwVersion[0] = 1U;
    J1939Dcm_DeviceId.HwVersion[1] = 0U;
    J1939Dcm_DeviceId.HwVersion[2] = 0U;
    J1939Dcm_DeviceId.HwVersion[3] = 0U;
    for (i = 0U; i < 4U; ++i) {
        J1939Dcm_DeviceId.EcuId[i] = 0U;
    }
    J1939Dcm_DeviceId.EcuId[0] = (uint8)'E';
    J1939Dcm_DeviceId.EcuId[1] = (uint8)'C';
    J1939Dcm_DeviceId.EcuId[2] = (uint8)'U';
    J1939Dcm_DeviceId.EcuId[3] = (uint8)'1';
}

void J1939Dcm_Init(void)
{
    uint8 i;

    for (i = 0U; i < (uint8)J1939DCM_FRAME_LENGTH; ++i) {
        J1939Dcm_TxBuffer[i] = J1939DCM_FRAME_PAD;
        J1939Dcm_LastFrame[i] = J1939DCM_FRAME_PAD;
    }
    J1939Dcm_LastFrameLength = 0U;
    J1939Dcm_CycleTimer = 0U;
    J1939Dcm_BroadcastPeriod = J1939DCM_BROADCAST_PERIOD_MS;
    J1939Dcm_Dm11Mode = J1939DCM_DM11_CLEAR_ALL;
    J1939Dcm_Dm12MultiFrame = FALSE;
    J1939Dcm_InitDeviceId();
    J1939Dcm_Statistics.TxFrames = 0UL;
    J1939Dcm_Statistics.Dm1Frames = 0UL;
    J1939Dcm_Statistics.Dm2Frames = 0UL;
    J1939Dcm_Statistics.Dm3Requests = 0UL;
    J1939Dcm_Statistics.Dm11Requests = 0UL;
    J1939Dcm_Statistics.Dm12Responses = 0UL;
    J1939Dcm_Initialized = TRUE;
}

void J1939Dcm_MainFunction(void)
{
    uint32 period = (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;

    if (J1939Dcm_Initialized == FALSE) {
        return;
    }

    J1939Dcm_CycleTimer += period;
    if (J1939Dcm_CycleTimer >= J1939Dcm_BroadcastPeriod) {
        J1939Dcm_CycleTimer -= J1939Dcm_BroadcastPeriod;
        J1939Dcm_SendDtcFrames(FALSE);
    }
}

Std_ReturnType J1939Dcm_RxIndication(PduIdType RxPduId,
                                     const PduInfoType *PduInfoPtr)
{
    const uint8 *data;
    uint32 pgn;
    uint8 i;
    uint8 status;
    uint32 dtc;

    (void)RxPduId;

    if (J1939Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduLength < 4U) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    data = PduInfoPtr->SduDataPtr;
    pgn = (uint32)data[1] |
          ((uint32)data[2] << 8) |
          ((uint32)data[3] << 16);
    if ((pgn == J1939DCM_PGN_REQUEST) && (PduInfoPtr->SduLength >= 7U)) {
        pgn = (uint32)data[4] |
              ((uint32)data[5] << 8) |
              ((uint32)data[6] << 16);
    }

    switch (pgn) {
    case J1939DCM_PGN_DM1:
    case J1939DCM_PGN_DM1_SPEC:
        J1939Dcm_SendDtcFrames(FALSE);
        return E_OK;

    case J1939DCM_PGN_DM2:
    case J1939DCM_PGN_DM2_SPEC:
        J1939Dcm_SendDtcFrames(TRUE);
        return E_OK;

    case J1939DCM_PGN_DM3:
    case J1939DCM_PGN_DM3_SPEC:
        /* 清除“历史激活”DTC（已确认且当前未失败）。 */
        ++J1939Dcm_Statistics.Dm3Requests;
        for (i = 0U; i < (uint8)DEM_NUM_DTC; ++i) {
            if ((Dem_GetDTCByIndex(i, &dtc, &status) == E_OK) &&
                (J1939Dcm_DtcMatches(status, TRUE) == TRUE)) {
                (void)Dem_ClearDTC(dtc);
            }
        }
        return E_OK;

    case J1939DCM_PGN_DM11:
        ++J1939Dcm_Statistics.Dm11Requests;
        if (J1939Dcm_Dm11Mode == J1939DCM_DM11_CLEAR_ALL) {
            (void)Dem_ClearDTC(0xFFFFFFFFUL);
        } else {
            boolean matchPrevious =
                (J1939Dcm_Dm11Mode == J1939DCM_DM11_CLEAR_PREVIOUSLY_ACTIVE)
                    ? TRUE : FALSE;
            for (i = 0U; i < (uint8)DEM_NUM_DTC; ++i) {
                if (Dem_GetDTCByIndex(i, &dtc, &status) != E_OK) {
                    continue;
                }
                if (J1939Dcm_DtcMatches(status, matchPrevious) == TRUE) {
                    (void)Dem_ClearDTC(dtc);
                }
            }
        }
        return E_OK;

    case J1939DCM_PGN_DM12:
    case J1939DCM_PGN_DM12_SPEC:
        J1939Dcm_SendDm12();
        return E_OK;

    default:
        return E_NOT_OK;
    }
}

Std_ReturnType J1939Dcm_Transmit(PduIdType TxPduId,
                                 const PduInfoType *PduInfoPtr)
{
    Std_ReturnType ret;

    if (J1939Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (PduInfoPtr->SduLength == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    ret = PduR_Transmit(TxPduId, PduInfoPtr);
    if (ret != E_OK) {
        ret = J1939Dcm_Hal_Transmit(TxPduId, PduInfoPtr);
    }
    return ret;
}

void J1939Dcm_TxConfirmation(PduIdType TxPduId, Std_ReturnType Result)
{
    (void)TxPduId;
    (void)Result;
}

Std_ReturnType J1939Dcm_SetDm11ClearMode(uint8 Mode)
{
    if (J1939Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((Mode != J1939DCM_DM11_CLEAR_ALL) &&
        (Mode != J1939DCM_DM11_CLEAR_PREVIOUSLY_ACTIVE) &&
        (Mode != J1939DCM_DM11_CLEAR_ACTIVE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    J1939Dcm_Dm11Mode = Mode;
    return E_OK;
}

Std_ReturnType J1939Dcm_GetDm11ClearMode(uint8 *Mode)
{
    if (Mode == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *Mode = J1939Dcm_Dm11Mode;
    return E_OK;
}

Std_ReturnType J1939Dcm_SetDm12MultiFrame(boolean Enable)
{
    if (J1939Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    J1939Dcm_Dm12MultiFrame = Enable;
    return E_OK;
}

Std_ReturnType J1939Dcm_SetDeviceId(const J1939Dcm_DeviceIdType *DeviceId)
{
    uint8 i;

    if (J1939Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (DeviceId == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < 17U; ++i) {
        J1939Dcm_DeviceId.Vin[i] = DeviceId->Vin[i];
    }
    for (i = 0U; i < 4U; ++i) {
        J1939Dcm_DeviceId.SwVersion[i] = DeviceId->SwVersion[i];
        J1939Dcm_DeviceId.HwVersion[i] = DeviceId->HwVersion[i];
        J1939Dcm_DeviceId.EcuId[i] = DeviceId->EcuId[i];
    }
    return E_OK;
}

Std_ReturnType J1939Dcm_SetBroadcastPeriod(uint32 periodMs)
{
    if (J1939Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (periodMs == 0UL) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    J1939Dcm_BroadcastPeriod = periodMs;
    return E_OK;
}

uint32 J1939Dcm_GetBroadcastPeriod(void)
{
    return J1939Dcm_BroadcastPeriod;
}

Std_ReturnType J1939Dcm_GetStatistics(J1939Dcm_StatisticsType *stats)
{
    if ((J1939Dcm_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_GET_MODE,
                       (J1939Dcm_Initialized == FALSE) ? BSW_E_PARAM_UNINIT
                                                       : BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = J1939Dcm_Statistics;
    return E_OK;
}

Std_ReturnType J1939Dcm_GetLastFrame(uint8 *buffer, uint8 *length)
{
    uint8 i;

    if (J1939Dcm_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((buffer == NULL_PTR) || (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (J1939Dcm_LastFrameLength == 0U) {
        return E_NOT_OK;
    }
    for (i = 0U; i < J1939Dcm_LastFrameLength; ++i) {
        buffer[i] = J1939Dcm_LastFrame[i];
    }
    *length = J1939Dcm_LastFrameLength;
    return E_OK;
}

void J1939Dcm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939DCM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_J1939DCM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
