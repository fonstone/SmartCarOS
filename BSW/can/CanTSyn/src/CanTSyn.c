/**
 * @file    CanTSyn.c
 * @brief   CanTSyn 实现：8 字节（秒+纳秒）时间帧，主/从角色。
 */

#include "CanTSyn.h"
#include "CanIf.h"
#include "StbM.h"
#include "Det.h"

#define CANTSYN_NANOS_PER_SECOND    ((uint32)1000000000UL)
#define CANTSYN_PDU_LENGTH          ((uint8)8U)

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint32 CanTSyn_Seconds;
static uint32 CanTSyn_Nanoseconds;
static CanTSyn_RoleType CanTSyn_Role;
static boolean CanTSyn_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define CANTSYN_WEAK    __attribute__((weak))
#else
#define CANTSYN_WEAK
#endif

CANTSYN_WEAK uint32 CanTSyn_Hal_GetElapsedNanoseconds(void)
{
    return 1000000UL;   /* 主机测试默认 1ms */
}

void CanTSyn_Init(void)
{
    CanTSyn_Seconds = 0U;
    CanTSyn_Nanoseconds = 0U;
    CanTSyn_Role = CANTSYN_ROLE_MASTER;
    CanTSyn_Initialized = TRUE;
}

void CanTSyn_MainFunction(void)
{
    if (CanTSyn_Initialized == FALSE) {
        return;
    }

    if (CanTSyn_Role == CANTSYN_ROLE_MASTER) {
        CanTSyn_Nanoseconds += CanTSyn_Hal_GetElapsedNanoseconds();
        while (CanTSyn_Nanoseconds >= CANTSYN_NANOS_PER_SECOND) {
            CanTSyn_Nanoseconds -= CANTSYN_NANOS_PER_SECOND;
            ++CanTSyn_Seconds;
        }
    }
}

Std_ReturnType CanTSyn_Transmit(PduIdType TxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 frame[CANTSYN_PDU_LENGTH];
    PduInfoType info;

    (void)PduInfoPtr;

    if (CanTSyn_Initialized == FALSE) {
        return E_NOT_OK;
    }

    frame[0] = (uint8)(CanTSyn_Seconds >> 24U);
    frame[1] = (uint8)(CanTSyn_Seconds >> 16U);
    frame[2] = (uint8)(CanTSyn_Seconds >> 8U);
    frame[3] = (uint8)(CanTSyn_Seconds);
    frame[4] = (uint8)(CanTSyn_Nanoseconds >> 24U);
    frame[5] = (uint8)(CanTSyn_Nanoseconds >> 16U);
    frame[6] = (uint8)(CanTSyn_Nanoseconds >> 8U);
    frame[7] = (uint8)(CanTSyn_Nanoseconds);

    info.SduDataPtr = frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = CANTSYN_PDU_LENGTH;
    return CanIf_Transmit(TxPduId, &info);
}

void CanTSyn_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    StbM_TimeStampType stamp;

    (void)RxPduId;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength < CANTSYN_PDU_LENGTH)) {
        return;
    }

    CanTSyn_Seconds = ((uint32)PduInfoPtr->SduDataPtr[0] << 24U) |
                      ((uint32)PduInfoPtr->SduDataPtr[1] << 16U) |
                      ((uint32)PduInfoPtr->SduDataPtr[2] << 8U) |
                      (uint32)PduInfoPtr->SduDataPtr[3];
    CanTSyn_Nanoseconds = ((uint32)PduInfoPtr->SduDataPtr[4] << 24U) |
                          ((uint32)PduInfoPtr->SduDataPtr[5] << 16U) |
                          ((uint32)PduInfoPtr->SduDataPtr[6] << 8U) |
                          (uint32)PduInfoPtr->SduDataPtr[7];

    stamp.seconds = CanTSyn_Seconds;
    stamp.nanoseconds = CanTSyn_Nanoseconds;
    (void)StbM_UpdateTime(0U, &stamp);
}

Std_ReturnType CanTSyn_GetTime(uint32 *seconds, uint32 *nanoseconds)
{
    if ((seconds == NULL_PTR) || (nanoseconds == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CAN, BSW_API_GET_MODE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *seconds = CanTSyn_Seconds;
    *nanoseconds = CanTSyn_Nanoseconds;
    return E_OK;
}

Std_ReturnType CanTSyn_SetRole(CanTSyn_RoleType role)
{
    if (role > CANTSYN_ROLE_SLAVE) {
        return E_NOT_OK;
    }
    CanTSyn_Role = role;
    return E_OK;
}

void CanTSyn_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_CAN, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_CAN;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
