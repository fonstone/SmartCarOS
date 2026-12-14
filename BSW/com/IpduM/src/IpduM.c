/**
 * @file    IpduM.c
 * @brief   IpduM 实现：选择子 + 载荷容器。
 */

#include "IpduM.h"
#include "PduR.h"
#include "Det.h"

typedef struct IpduM_ContainerType_tag {
    uint8 selector;
    uint8 length;
    uint8 data[IPDUM_CONTAINER_SIZE];
} IpduM_ContainerType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static IpduM_ContainerType IpduM_Containers[IPDUM_MAX_CONTAINERS];
static boolean IpduM_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

Std_ReturnType IpduM_Init(void)
{
    IpduM_PduIdType i;

    for (i = 0U; i < IPDUM_MAX_CONTAINERS; ++i) {
        IpduM_Containers[i].selector = 0U;
        IpduM_Containers[i].length = 0U;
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
    if ((containerId >= IPDUM_MAX_CONTAINERS) || (IpduM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    IpduM_Containers[containerId].selector = selector;
    return E_OK;
}

Std_ReturnType IpduM_WriteContainer(IpduM_PduIdType containerId,
                                    const uint8 *data, uint8 length)
{
    uint8 i;

    if ((containerId >= IPDUM_MAX_CONTAINERS) || (data == NULL_PTR) ||
        (length > IPDUM_CONTAINER_SIZE)) {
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

    if ((containerId >= IPDUM_MAX_CONTAINERS) || (data == NULL_PTR) ||
        (length == NULL_PTR)) {
        return E_NOT_OK;
    }

    for (i = 0U; i < IpduM_Containers[containerId].length; ++i) {
        data[i] = IpduM_Containers[containerId].data[i];
    }
    *length = IpduM_Containers[containerId].length;
    return E_OK;
}

Std_ReturnType IpduM_Transmit(IpduM_PduIdType containerId,
                              const PduInfoType *PduInfoPtr)
{
    uint8 payload[IPDUM_CONTAINER_SIZE + 1U];
    PduInfoType info;

    (void)PduInfoPtr;

    if ((containerId >= IPDUM_MAX_CONTAINERS) || (IpduM_Initialized == FALSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    payload[0] = IpduM_Containers[containerId].selector;
    {
        uint8 i;
        for (i = 0U; i < IpduM_Containers[containerId].length; ++i) {
            payload[i + 1U] = IpduM_Containers[containerId].data[i];
        }
    }

    info.SduDataPtr = payload;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = (PduLengthType)(IpduM_Containers[containerId].length + 1U);
    return PduR_Transmit((PduIdType)containerId, &info);
}

void IpduM_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    uint8 i;

    if ((PduInfoPtr == NULL_PTR) || (PduInfoPtr->SduDataPtr == NULL_PTR) ||
        (PduInfoPtr->SduLength == 0U)) {
        return;
    }
    if (RxPduId >= IPDUM_MAX_CONTAINERS) {
        return;
    }

    IpduM_Containers[RxPduId].selector = PduInfoPtr->SduDataPtr[0];
    IpduM_Containers[RxPduId].length =
        (uint8)((PduInfoPtr->SduLength > (IPDUM_CONTAINER_SIZE + 1U))
                    ? IPDUM_CONTAINER_SIZE
                    : (PduInfoPtr->SduLength - 1U));
    for (i = 0U; i < IpduM_Containers[RxPduId].length; ++i) {
        IpduM_Containers[RxPduId].data[i] = PduInfoPtr->SduDataPtr[i + 1U];
    }
}

void IpduM_MainFunctionTx(void)
{
    /* 容器发送由上层事件驱动；保留周期钩子用于超时监控。 */
}

void IpduM_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_IPDUM, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_IPDUM;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}
