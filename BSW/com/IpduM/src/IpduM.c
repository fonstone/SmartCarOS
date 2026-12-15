/**
 * @file    IpduM.c
 * @brief   IpduM 实现：选择子 + 载荷容器 + 子 PDU 复用/拆包。
 */

#include "IpduM.h"
#include "PduR.h"
#include "Det.h"

typedef struct IpduM_SubPduType_tag {
    boolean configured;
    uint8   selector;
    uint8   offset;
    uint8   length;
} IpduM_SubPduType;

typedef struct IpduM_ContainerType_tag {
    uint8 selector;
    uint8 length;
    uint8 data[IPDUM_CONTAINER_SIZE];
    boolean pending;
    IpduM_SubPduType subPdu[IPDUM_MAX_SUB_PDU];
} IpduM_ContainerType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static IpduM_ContainerType IpduM_Containers[IPDUM_MAX_CONTAINERS];
static boolean IpduM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

static boolean IpduM_ValidContainer(IpduM_PduIdType containerId)
{
    return ((IpduM_Initialized == TRUE) &&
            (containerId < IPDUM_MAX_CONTAINERS)) ? TRUE : FALSE;
}

Std_ReturnType IpduM_Init(void)
{
    IpduM_PduIdType i;
    uint8 j;

    for (i = 0U; i < IPDUM_MAX_CONTAINERS; ++i) {
        IpduM_Containers[i].selector = 0U;
        IpduM_Containers[i].length = 0U;
        IpduM_Containers[i].pending = FALSE;
        for (j = 0U; j < IPDUM_CONTAINER_SIZE; ++j) {
            IpduM_Containers[i].data[j] = 0U;
        }
        for (j = 0U; j < IPDUM_MAX_SUB_PDU; ++j) {
            IpduM_Containers[i].subPdu[j].configured = FALSE;
            IpduM_Containers[i].subPdu[j].selector = 0U;
            IpduM_Containers[i].subPdu[j].offset = 0U;
            IpduM_Containers[i].subPdu[j].length = 0U;
        }
    }
    IpduM_Initialized = TRUE;
    return E_OK;
}

void IpduM_DeInit(void)
{
    IpduM_Initialized = FALSE;
}

Std_ReturnType IpduM_SetMuxSelector(IpduM_PduIdType containerId, uint8 selector)
{
    if (IpduM_ValidContainer(containerId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    IpduM_Containers[containerId].selector = selector;
    return E_OK;
}

uint8 IpduM_GetMuxSelector(IpduM_PduIdType containerId)
{
    if (IpduM_ValidContainer(containerId) == FALSE) {
        return 0U;
    }
    return IpduM_Containers[containerId].selector;
}

Std_ReturnType IpduM_WriteContainer(IpduM_PduIdType containerId,
                                    const uint8 *data, uint8 length)
{
    uint8 i;

    if ((IpduM_ValidContainer(containerId) == FALSE) ||
        (data == NULL_PTR) || (length > IPDUM_CONTAINER_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        IpduM_Containers[containerId].data[i] = data[i];
    }
    IpduM_Containers[containerId].length = length;
    return E_OK;
}

Std_ReturnType IpduM_ReadContainer(IpduM_PduIdType containerId,
                                   uint8 *data, uint8 *length)
{
    uint8 i;

    if (IpduM_ValidContainer(containerId) == FALSE) {
        return E_NOT_OK;
    }
    if ((data == NULL_PTR) || (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < IpduM_Containers[containerId].length; ++i) {
        data[i] = IpduM_Containers[containerId].data[i];
    }
    *length = IpduM_Containers[containerId].length;
    return E_OK;
}

Std_ReturnType IpduM_RegisterSubPdu(IpduM_PduIdType containerId, uint8 slot,
                                    uint8 selector, uint8 offset, uint8 length)
{
    IpduM_ContainerType *container;

    if (IpduM_ValidContainer(containerId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((slot >= IPDUM_MAX_SUB_PDU) || (length == 0U) ||
        ((uint16)offset + (uint16)length > IPDUM_CONTAINER_SIZE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    container = &IpduM_Containers[containerId];
    container->subPdu[slot].configured = TRUE;
    container->subPdu[slot].selector = selector;
    container->subPdu[slot].offset = offset;
    container->subPdu[slot].length = length;
    return E_OK;
}

Std_ReturnType IpduM_WriteSubPdu(IpduM_PduIdType containerId, uint8 slot,
                                 const uint8 *data, uint8 length)
{
    IpduM_ContainerType *container;
    const IpduM_SubPduType *sub;
    uint8 i;

    if (IpduM_ValidContainer(containerId) == FALSE) {
        return E_NOT_OK;
    }
    if ((slot >= IPDUM_MAX_SUB_PDU) || (data == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    container = &IpduM_Containers[containerId];
    sub = &container->subPdu[slot];
    if ((sub->configured == FALSE) || (length > sub->length) ||
        (sub->selector != container->selector)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_TRANSMIT, BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        container->data[(uint16)sub->offset + i] = data[i];
    }
    if ((uint16)sub->offset + length > container->length) {
        container->length = (uint8)((uint16)sub->offset + length);
    }
    container->pending = TRUE;
    return E_OK;
}

Std_ReturnType IpduM_ReadSubPdu(IpduM_PduIdType containerId, uint8 slot,
                                uint8 *data, uint8 capacity, uint8 *length)
{
    const IpduM_ContainerType *container;
    const IpduM_SubPduType *sub;
    uint8 copyLength;
    uint8 i;

    if (IpduM_ValidContainer(containerId) == FALSE) {
        return E_NOT_OK;
    }
    if ((slot >= IPDUM_MAX_SUB_PDU) || (data == NULL_PTR) ||
        (length == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    container = &IpduM_Containers[containerId];
    sub = &container->subPdu[slot];
    if (sub->configured == FALSE) {
        return E_NOT_OK;
    }
    copyLength = sub->length;
    if (copyLength > capacity) {
        return E_NOT_OK;
    }
    for (i = 0U; i < copyLength; ++i) {
        uint16 source = (uint16)sub->offset + i;

        data[i] = (source < IPDUM_CONTAINER_SIZE) ? container->data[source] : 0U;
    }
    *length = copyLength;
    return E_OK;
}

Std_ReturnType IpduM_Transmit(IpduM_PduIdType containerId,
                              const PduInfoType *PduInfoPtr)
{
    uint8 payload[IPDUM_CONTAINER_SIZE + 1U];
    PduInfoType info;
    uint8 i;

    (void)PduInfoPtr;

    if (IpduM_ValidContainer(containerId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    payload[0] = IpduM_Containers[containerId].selector;
    for (i = 0U; i < IpduM_Containers[containerId].length; ++i) {
        payload[i + 1U] = IpduM_Containers[containerId].data[i];
    }

    info.SduDataPtr = payload;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)(IpduM_Containers[containerId].length + 1U);
    IpduM_Containers[containerId].pending = FALSE;
    return PduR_Transmit((PduIdType)containerId, &info);
}

void IpduM_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 i;
    uint16 maxLength;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength == 0U) || (IpduM_Initialized == FALSE)) {
        return;
    }
    if (RxPduId >= (PduIdType)IPDUM_MAX_CONTAINERS) {
        return;
    }

    IpduM_Containers[RxPduId].selector = PduInfoPtr->SduDataPtr[0];
    maxLength = PduInfoPtr->SduLength - 1U;
    if (maxLength > IPDUM_CONTAINER_SIZE) {
        maxLength = IPDUM_CONTAINER_SIZE;
    }
    IpduM_Containers[RxPduId].length = (uint8)maxLength;
    for (i = 0U; i < IpduM_Containers[RxPduId].length; ++i) {
        IpduM_Containers[RxPduId].data[i] = PduInfoPtr->SduDataPtr[i + 1U];
    }
}

void IpduM_MainFunctionTx(void)
{
    IpduM_PduIdType containerId;

    if (IpduM_Initialized == FALSE) {
        return;
    }
    for (containerId = 0U; containerId < IPDUM_MAX_CONTAINERS; ++containerId) {
        if (IpduM_Containers[containerId].pending == TRUE) {
            (void)IpduM_Transmit(containerId, NULL_PTR);
        }
    }
}

void IpduM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_IPDUM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
