/**
 * @file    J1939Rm.c
 * @brief   J1939 请求管理实现。
 */

#include "J1939Rm.h"
#include "Det.h"

typedef struct J1939Rm_RequestType_tag {
    uint32 pgn;
    uint8  priority;
    uint8  destination;
    uint8  data[8];
    uint8  length;
    J1939Rm_StatusType status;
} J1939Rm_RequestType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static J1939Rm_RequestType J1939Rm_Queue[J1939RM_QUEUE_SIZE];
static boolean J1939Rm_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define J1939RM_WEAK    __attribute__((weak))
#else
#define J1939RM_WEAK
#endif

J1939RM_WEAK Std_ReturnType J1939Rm_Hal_Transmit(uint32 pgn, uint8 priority,
                                                 uint8 destination,
                                                 const uint8 *data, uint8 length)
{
    (void)pgn;
    (void)priority;
    (void)destination;
    (void)data;
    (void)length;
    return E_OK;
}

void J1939Rm_Init(void)
{
    uint8 i;

    for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
        J1939Rm_Queue[i].pgn = 0UL;
        J1939Rm_Queue[i].priority = 6U;
        J1939Rm_Queue[i].destination = 0xFFU;
        J1939Rm_Queue[i].length = 0U;
        J1939Rm_Queue[i].status = J1939RM_STATUS_FREE;
    }
    J1939Rm_Initialized = TRUE;
}

void J1939Rm_MainFunction(void)
{
    uint8 i;

    if (J1939Rm_Initialized == FALSE) {
        return;
    }

    for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
        if (J1939Rm_Queue[i].status == J1939RM_STATUS_PENDING) {
            if (J1939Rm_Hal_Transmit(J1939Rm_Queue[i].pgn,
                                     J1939Rm_Queue[i].priority,
                                     J1939Rm_Queue[i].destination,
                                     J1939Rm_Queue[i].data,
                                     J1939Rm_Queue[i].length) == E_OK) {
                J1939Rm_Queue[i].status = J1939RM_STATUS_SENT;
            } else {
                J1939Rm_Queue[i].status = J1939RM_STATUS_FAILED;
            }
        }
    }
}

Std_ReturnType J1939Rm_Request(uint32 pgn, uint8 priority, uint8 destination,
                               const uint8 *data, uint8 length)
{
    uint8 i;
    uint8 j;

    if ((J1939Rm_Initialized == FALSE) || (data == NULL_PTR) ||
        (length > 8U) || (priority > 7U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
        if (J1939Rm_Queue[i].status == J1939RM_STATUS_FREE) {
            J1939Rm_Queue[i].pgn = pgn;
            J1939Rm_Queue[i].priority = priority;
            J1939Rm_Queue[i].destination = destination;
            J1939Rm_Queue[i].length = length;
            for (j = 0U; j < length; ++j) {
                J1939Rm_Queue[i].data[j] = data[j];
            }
            J1939Rm_Queue[i].status = J1939RM_STATUS_PENDING;
            return E_OK;
        }
    }
    return E_NOT_OK;
}

J1939Rm_StatusType J1939Rm_GetStatus(uint32 pgn)
{
    uint8 i;

    for (i = 0U; i < J1939RM_QUEUE_SIZE; ++i) {
        if ((J1939Rm_Queue[i].pgn == pgn) &&
            (J1939Rm_Queue[i].status != J1939RM_STATUS_FREE)) {
            return J1939Rm_Queue[i].status;
        }
    }
    return J1939RM_STATUS_FREE;
}

void J1939Rm_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_J1939RM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_J1939RM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
