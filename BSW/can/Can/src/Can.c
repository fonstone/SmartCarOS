/**
 * @file    Can.c
 * @brief   Can 实现：控制器状态 + 发送队列 + 仿真回环。
 */

#include "Can.h"
#include "CanIf.h"
#include "Det.h"

#define CAN_NUM_CONTROLLERS ((Can_ControllerType)BSW_CFG_CAN_MAX_CONTROLLER)
#define CAN_NUM_HOH         ((Can_HwHandleType)BSW_CFG_CAN_MAX_HOH)
#define CAN_TX_QUEUE_SIZE   ((uint8)8U)

typedef struct Can_HohConfigType_tag {
    uint8 controller;
    boolean tx;
    Can_IdType id;
} Can_HohConfigType;

typedef struct Can_TxQueueType_tag {
    Can_PduType pdu;
    Can_HwHandleType hoh;
    boolean used;
} Can_TxQueueType;

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/* HOH 0..15 为发送，16..23 为接收。 */
static const Can_HohConfigType Can_HohConfig[CAN_NUM_HOH] = {
    { 0U, TRUE,  0x100U }, { 0U, TRUE,  0x101U }, { 0U, TRUE,  0x102U },
    { 0U, TRUE,  0x103U }, { 0U, TRUE,  0x104U }, { 0U, TRUE,  0x105U },
    { 0U, TRUE,  0x106U }, { 0U, TRUE,  0x107U },
    { 0U, TRUE,  0x108U }, { 0U, TRUE,  0x109U }, { 0U, TRUE,  0x10AU },
    { 0U, TRUE,  0x10BU }, { 0U, TRUE,  0x10CU }, { 0U, TRUE,  0x10DU },
    { 0U, TRUE,  0x10EU }, { 0U, TRUE,  0x10FU },
    { 0U, FALSE, 0x200U }, { 0U, FALSE, 0x201U }, { 0U, FALSE, 0x202U },
    { 0U, FALSE, 0x203U }, { 0U, FALSE, 0x204U }, { 0U, FALSE, 0x205U },
    { 0U, FALSE, 0x206U }, { 0U, FALSE, 0x207U },
    { 0U, FALSE, 0x208U }, { 0U, FALSE, 0x209U }, { 0U, FALSE, 0x20AU },
    { 0U, FALSE, 0x20BU }, { 0U, FALSE, 0x20CU }, { 0U, FALSE, 0x20DU },
    { 0U, FALSE, 0x20EU }, { 0U, FALSE, 0x20FU }
};

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Can_StateType Can_State[CAN_NUM_CONTROLLERS];
static Can_ControllerModeType Can_Mode[CAN_NUM_CONTROLLERS];
static Can_TxQueueType Can_TxQueue[CAN_NUM_CONTROLLERS][CAN_TX_QUEUE_SIZE];
static uint8 Can_TxHead[CAN_NUM_CONTROLLERS];
static uint8 Can_TxTail[CAN_NUM_CONTROLLERS];
static boolean Can_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define CAN_WEAK    __attribute__((weak))
#else
#define CAN_WEAK
#endif

CAN_WEAK Can_ReturnType Can_Hal_Transmit(uint8 controller, const Can_PduType *pdu)
{
    (void)controller;
    (void)pdu;
    return CAN_OK;
}

void Can_Init(void)
{
    Can_ControllerType c;
    uint8 i;

    for (c = 0U; c < CAN_NUM_CONTROLLERS; ++c) {
        Can_State[c] = CAN_CS_STOPPED;
        Can_Mode[c] = CAN_MODE_NORMAL;
        Can_TxHead[c] = 0U;
        Can_TxTail[c] = 0U;
        for (i = 0U; i < CAN_TX_QUEUE_SIZE; ++i) {
            Can_TxQueue[c][i].used = FALSE;
        }
    }
    Can_Initialized = TRUE;
}

void Can_DeInit(void)
{
    Can_Initialized = FALSE;
}

Can_ReturnType Can_Write(Can_HwHandleType Hth, const Can_PduType *PduInfo)
{
    uint8 controller;
    uint8 next;

    if ((Hth >= CAN_NUM_HOH) || (PduInfo == NULL_PTR) ||
        (Can_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CAN, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return CAN_NOT_OK;
    }
    if (Can_HohConfig[Hth].tx == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_CAN, BSW_API_TRANSMIT, BSW_E_PARAM_CONFIG);
        return CAN_NOT_OK;
    }

    controller = Can_HohConfig[Hth].controller;
    if (Can_State[controller] != CAN_CS_STARTED) {
        return CAN_NOT_OK;
    }

    next = (uint8)((Can_TxHead[controller] + 1U) % CAN_TX_QUEUE_SIZE);
    if (next == Can_TxTail[controller]) {
        return CAN_BUSY;
    }

    Can_TxQueue[controller][Can_TxHead[controller]].pdu = *PduInfo;
    Can_TxQueue[controller][Can_TxHead[controller]].pdu.id = Can_HohConfig[Hth].id;
    Can_TxQueue[controller][Can_TxHead[controller]].hoh = Hth;
    Can_TxQueue[controller][Can_TxHead[controller]].used = TRUE;
    Can_TxHead[controller] = next;

    return CAN_OK;
}

Can_ReturnType Can_CancelTx(Can_HwHandleType Hth)
{
    Can_ControllerType c;
    Can_TxQueueType tmp[CAN_TX_QUEUE_SIZE];
    boolean removed = FALSE;

    if ((Hth >= CAN_NUM_HOH) || (Can_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CAN, BSW_API_CANCEL_TRANSMIT,
                       BSW_E_PARAM_ID);
        return CAN_NOT_OK;
    }
    for (c = 0U; c < CAN_NUM_CONTROLLERS; ++c) {
        uint8 count = 0U;
        uint8 tail = Can_TxTail[c];
        uint8 head = Can_TxHead[c];

        while (tail != head) {
            Can_TxQueueType *entry = &Can_TxQueue[c][tail];
            if ((entry->used == TRUE) && (entry->hoh == Hth) &&
                (removed == FALSE)) {
                removed = TRUE;
                entry->used = FALSE;
            } else if ((entry->used == TRUE) &&
                       (count < CAN_TX_QUEUE_SIZE)) {
                tmp[count] = *entry;
                ++count;
            } else {
                /* 跳过空槽。 */
            }
            tail = (uint8)((tail + 1U) % CAN_TX_QUEUE_SIZE);
        }
        if (removed == TRUE) {
            uint8 i;

            for (i = 0U; i < CAN_TX_QUEUE_SIZE; ++i) {
                Can_TxQueue[c][i].used = FALSE;
            }
            for (i = 0U; i < count; ++i) {
                Can_TxQueue[c][i] = tmp[i];
            }
            Can_TxTail[c] = 0U;
            Can_TxHead[c] = (uint8)(count % CAN_TX_QUEUE_SIZE);
            return CAN_OK;
        }
    }
    return CAN_NOT_OK;
}

Can_ReturnType Can_SetControllerMode(Can_ControllerType controller,
                                     Can_ControllerModeType mode)
{
    if ((controller >= CAN_NUM_CONTROLLERS) || (Can_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_CAN, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return CAN_NOT_OK;
    }
    if (mode > CAN_MODE_LOOPBACK) {
        BSW_DET_REPORT(BSW_MODULE_ID_CAN, BSW_API_SET_MODE, BSW_E_PARAM_MODE);
        return CAN_NOT_OK;
    }

    Can_Mode[controller] = mode;
    Can_State[controller] = (mode == CAN_MODE_SILENT) ? CAN_CS_STOPPED : CAN_CS_STARTED;
    return CAN_OK;
}

Can_ControllerModeType Can_GetControllerMode(Can_ControllerType controller)
{
    if (controller >= CAN_NUM_CONTROLLERS) {
        return CAN_MODE_SILENT;
    }
    return Can_Mode[controller];
}

Can_StateType Can_GetControllerState(Can_ControllerType controller)
{
    if (controller >= CAN_NUM_CONTROLLERS) {
        return CAN_CS_UNINIT;
    }
    return Can_State[controller];
}

void Can_MainFunction_Write(void)
{
    Can_ControllerType c;
    Can_HwHandleType hoh;

    if (Can_Initialized == FALSE) {
        return;
    }

    for (c = 0U; c < CAN_NUM_CONTROLLERS; ++c) {
        while (Can_TxTail[c] != Can_TxHead[c]) {
            Can_TxQueueType *entry = &Can_TxQueue[c][Can_TxTail[c]];
            Can_PduType pdu = entry->pdu;

            (void)Can_Hal_Transmit(c, &pdu);

            /* 仿真回环：匹配接收 HOH 的帧回灌 CanIf。 */
            for (hoh = 0U; hoh < CAN_NUM_HOH; ++hoh) {
                if ((Can_HohConfig[hoh].tx == FALSE) &&
                    (Can_HohConfig[hoh].id == pdu.id)) {
                    PduInfoType info;
                    info.SduDataPtr = entry->pdu.data;
                    info.SduMetaDataPtr = NULL_PTR;
                    info.SduLength = entry->pdu.length;
                    CanIf_RxIndication(hoh, &info);
                }
            }

            CanIf_TxConfirmation(entry->hoh);
            entry->used = FALSE;
            Can_TxTail[c] = (uint8)((Can_TxTail[c] + 1U) % CAN_TX_QUEUE_SIZE);
        }
    }
}

void Can_MainFunction_Read(void)
{
    /* 接收由中断/回环驱动，主函数保留用于总线关闭恢复。 */
}

void Can_GetVersionInfo(Std_VersionInfoType *versioninfo)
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
