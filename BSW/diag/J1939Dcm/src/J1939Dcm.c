/**
 * @file    J1939Dcm.c
 * @brief   J1939Dcm 实现：DM1/DM2 组帧、周期广播与 DM3/DM11 清除。
 */

#include "J1939Dcm.h"
#include "Dem.h"
#include "PduR.h"
#include "Det.h"

#define J1939DCM_FRAME_LENGTH           ((uint16)8U)
#define J1939DCM_TX_PDU_ID              ((PduIdType)0x0D01U)
#define J1939DCM_BROADCAST_PERIOD_MS    ((uint32)1000U)
#define J1939DCM_MAX_DTC_PER_FRAME      ((uint8)1U)
#define J1939DCM_DTC_SIZE               ((uint8)4U)
#define J1939DCM_FRAME_PAD              ((uint8)0xFFU)
#define J1939DCM_SPN_MASK               ((uint32)0x0007FFFFUL)
#define J1939DCM_FMI_MASK               ((uint32)0x0000001FUL)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8   J1939Dcm_TxBuffer[J1939DCM_FRAME_LENGTH];
static uint32  J1939Dcm_CycleTimer;
static boolean J1939Dcm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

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
 * @brief  组一帧 DM1/DM2；返回 TRUE 表示至少包含一个 DTC。
 */
static boolean J1939Dcm_BuildFrame(uint8 *buffer, boolean previouslyActive)
{
    uint8 i;
    uint8 count = 0U;
    uint8 index;
    uint8 status;
    uint32 dtc;

    for (i = 0U; i < (uint8)J1939DCM_FRAME_LENGTH; ++i) {
        buffer[i] = J1939DCM_FRAME_PAD;
    }
    buffer[0] = 0x00U;
    buffer[1] = 0x00U;

    for (i = 0U; i < (uint8)DEM_NUM_DTC; ++i) {
        if (count >= J1939DCM_MAX_DTC_PER_FRAME) {
            break;
        }
        if ((Dem_GetDTCByIndex(i, &dtc, &status) == E_OK) &&
            (J1939Dcm_DtcMatches(status, previouslyActive) == TRUE)) {
            index = (uint8)(2U + (count * J1939DCM_DTC_SIZE));
            J1939Dcm_EncodeDtc(&buffer[index], dtc);
            ++count;
        }
    }

    if (count > 0U) {
        buffer[0] = J1939DCM_LAMP_AWL_ON;
        return TRUE;
    }
    return FALSE;
}

/**
 * @brief  发送当前 8 字节广播缓冲。
 */
static Std_ReturnType J1939Dcm_SendFrame(uint8 *buffer)
{
    PduInfoType info;

    info.SduDataPtr = buffer;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = J1939DCM_FRAME_LENGTH;

    return J1939Dcm_Transmit(J1939DCM_TX_PDU_ID, &info);
}

void J1939Dcm_Init(void)
{
    uint8 i;

    for (i = 0U; i < (uint8)J1939DCM_FRAME_LENGTH; ++i) {
        J1939Dcm_TxBuffer[i] = J1939DCM_FRAME_PAD;
    }
    J1939Dcm_CycleTimer = 0U;
    J1939Dcm_Initialized = TRUE;
}

void J1939Dcm_MainFunction(void)
{
    uint32 period = (uint32)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;

    if (J1939Dcm_Initialized == FALSE) {
        return;
    }

    J1939Dcm_CycleTimer += period;
    if (J1939Dcm_CycleTimer >= J1939DCM_BROADCAST_PERIOD_MS) {
        J1939Dcm_CycleTimer = 0U;
        (void)J1939Dcm_BuildFrame(J1939Dcm_TxBuffer, FALSE);
        (void)J1939Dcm_SendFrame(J1939Dcm_TxBuffer);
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

    switch (pgn) {
    case J1939DCM_PGN_DM1:
        (void)J1939Dcm_BuildFrame(J1939Dcm_TxBuffer, FALSE);
        (void)J1939Dcm_SendFrame(J1939Dcm_TxBuffer);
        return E_OK;

    case J1939DCM_PGN_DM2:
        (void)J1939Dcm_BuildFrame(J1939Dcm_TxBuffer, TRUE);
        (void)J1939Dcm_SendFrame(J1939Dcm_TxBuffer);
        return E_OK;

    case J1939DCM_PGN_DM3:
        /* 清除“历史激活”DTC（已确认且当前未失败）。 */
        for (i = 0U; i < (uint8)DEM_NUM_DTC; ++i) {
            if ((Dem_GetDTCByIndex(i, &dtc, &status) == E_OK) &&
                (J1939Dcm_DtcMatches(status, TRUE) == TRUE)) {
                (void)Dem_ClearDTC(dtc);
            }
        }
        return E_OK;

    case J1939DCM_PGN_DM11:
        /* 清除全部 DTC。 */
        (void)Dem_ClearDTC(0xFFFFFFFFUL);
        return E_OK;

    default:
        return E_NOT_OK;
    }
}

Std_ReturnType J1939Dcm_Transmit(PduIdType TxPduId,
                                 const PduInfoType *PduInfoPtr)
{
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

    return PduR_Transmit(TxPduId, PduInfoPtr);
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
