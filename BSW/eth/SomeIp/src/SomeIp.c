/**
 * @file    SomeIp.c
 * @brief   SomeIp 实现：大端序组帧/解析 + 拥塞重试队列。
 */

#include "SomeIp.h"
#include "SoAd.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static uint8 SomeIp_TxBuffer[SOMEIP_MAX_FRAME];
static uint8 SomeIp_Queue[SOMEIP_QUEUE_DEPTH][SOMEIP_MAX_FRAME];
static uint16 SomeIp_QueueLength[SOMEIP_QUEUE_DEPTH];
static uint8 SomeIp_QueueHead;
static uint8 SomeIp_QueueTail;
static uint8 SomeIp_QueueCount;
static uint16 SomeIp_SessionId;
static boolean SomeIp_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  大端写入 16 位。
 */
static void SomeIp_WriteBe16(uint8 *data, uint16 value)
{
    data[0] = (uint8)(value >> 8);
    data[1] = (uint8)(value & 0x00FFU);
}

/**
 * @brief  大端写入 32 位。
 */
static void SomeIp_WriteBe32(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value >> 24);
    data[1] = (uint8)((value >> 16) & 0x000000FFUL);
    data[2] = (uint8)((value >> 8) & 0x000000FFUL);
    data[3] = (uint8)(value & 0x000000FFUL);
}

/**
 * @brief  大端读取 16 位。
 */
static uint16 SomeIp_ReadBe16(const uint8 *data)
{
    return (uint16)(((uint16)data[0] << 8) | (uint16)data[1]);
}

/**
 * @brief  大端读取 32 位。
 */
static uint32 SomeIp_ReadBe32(const uint8 *data)
{
    return ((uint32)data[0] << 24) | ((uint32)data[1] << 16) |
           ((uint32)data[2] << 8) | ((uint32)data[3]);
}

/**
 * @brief  把一帧放入重试队列。
 */
static Std_ReturnType SomeIp_Enqueue(const uint8 *frame, uint16 length)
{
    uint8 *slot;
    uint16 i;

    if (SomeIp_QueueCount >= SOMEIP_QUEUE_DEPTH) {
        return E_NOT_OK;
    }

    slot = SomeIp_Queue[SomeIp_QueueHead];
    for (i = 0U; i < length; ++i) {
        slot[i] = frame[i];
    }
    SomeIp_QueueLength[SomeIp_QueueHead] = length;
    SomeIp_QueueHead = (uint8)((SomeIp_QueueHead + 1U) % SOMEIP_QUEUE_DEPTH);
    ++SomeIp_QueueCount;
    return E_OK;
}

/**
 * @brief  直接把一帧交给 SoAd。
 */
static Std_ReturnType SomeIp_TransmitFrame(const uint8 *frame, uint16 length)
{
    PduInfoType info;

    info.SduDataPtr = (uint8 *)frame;
    info.SduMetaDataPtr = NULL_PTR;
    info.SduLength = length;
    return SoAd_Transmit(SOMEIP_PDU_ID, &info);
}

/**
 * @brief  分配下一个会话号（跳过 0）。
 */
static uint16 SomeIp_NextSessionId(void)
{
    ++SomeIp_SessionId;
    if (SomeIp_SessionId == 0U) {
        SomeIp_SessionId = 1U;
    }
    return SomeIp_SessionId;
}

void SomeIp_Init(void)
{
    uint8 i;

    SoAd_Init();

    for (i = 0U; i < SOMEIP_QUEUE_DEPTH; ++i) {
        SomeIp_QueueLength[i] = 0U;
    }
    SomeIp_QueueHead = 0U;
    SomeIp_QueueTail = 0U;
    SomeIp_QueueCount = 0U;
    SomeIp_SessionId = 0U;
    SomeIp_Initialized = TRUE;
}

void SomeIp_MainFunction(void)
{
    uint8 retries;

    if (SomeIp_Initialized == FALSE) {
        return;
    }

    retries = 0U;
    while ((SomeIp_QueueCount > 0U) && (retries < SOMEIP_QUEUE_DEPTH)) {
        if (SomeIp_TransmitFrame(SomeIp_Queue[SomeIp_QueueTail],
                                 SomeIp_QueueLength[SomeIp_QueueTail]) != E_OK) {
            break;      /* 仍然拥塞，下周期再试。 */
        }
        SomeIp_QueueTail = (uint8)((SomeIp_QueueTail + 1U) % SOMEIP_QUEUE_DEPTH);
        --SomeIp_QueueCount;
        ++retries;
    }
}

Std_ReturnType SomeIp_Send(uint16 serviceId, uint16 methodId,
                           const uint8 *payload, uint16 len)
{
    return SomeIp_SendMessage(serviceId, methodId, SOMEIP_MSG_REQUEST,
                              payload, len);
}

Std_ReturnType SomeIp_SendMessage(uint16 serviceId, uint16 methodId,
                                  SomeIp_MessageTypeType messageType,
                                  const uint8 *payload, uint16 len)
{
    uint16 frameLength;
    uint16 i;
    Std_ReturnType result;

    if (SomeIp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((payload == NULL_PTR) && (len > 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (len > SOMEIP_MAX_PAYLOAD) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if ((messageType != SOMEIP_MSG_REQUEST) &&
        (messageType != SOMEIP_MSG_REQUEST_NO_RETURN) &&
        (messageType != SOMEIP_MSG_NOTIFICATION) &&
        (messageType != SOMEIP_MSG_RESPONSE) &&
        (messageType != SOMEIP_MSG_ERROR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_TRANSMIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    /* 组 16 字节头。 */
    SomeIp_WriteBe16(&SomeIp_TxBuffer[0], serviceId);
    SomeIp_WriteBe16(&SomeIp_TxBuffer[2], methodId);
    SomeIp_WriteBe32(&SomeIp_TxBuffer[4], (uint32)8U + (uint32)len);
    SomeIp_WriteBe16(&SomeIp_TxBuffer[8], SOMEIP_CLIENT_ID);
    SomeIp_WriteBe16(&SomeIp_TxBuffer[10], SomeIp_NextSessionId());
    SomeIp_TxBuffer[12] = SOMEIP_PROTOCOL_VERSION;
    SomeIp_TxBuffer[13] = SOMEIP_INTERFACE_VERSION;
    SomeIp_TxBuffer[14] = (uint8)messageType;
    SomeIp_TxBuffer[15] = (uint8)SOMEIP_RET_OK;

    for (i = 0U; i < len; ++i) {
        SomeIp_TxBuffer[SOMEIP_HEADER_LENGTH + i] = payload[i];
    }
    frameLength = (uint16)(SOMEIP_HEADER_LENGTH + len);

    result = SomeIp_TransmitFrame(SomeIp_TxBuffer, frameLength);
    if (result != E_OK) {
        /* 套接字拥塞：入重试队列，主函数补发。 */
        return SomeIp_Enqueue(SomeIp_TxBuffer, frameLength);
    }
    return E_OK;
}

Std_ReturnType SomeIp_Receive(const uint8 *frame, uint16 len,
                              uint16 *serviceId, uint16 *methodId,
                              uint8 *payload, uint16 capacity,
                              uint16 *payloadLen)
{
    uint32 messageLength;
    uint16 dataLength;
    uint16 i;

    if ((frame == NULL_PTR) || (serviceId == NULL_PTR) ||
        (methodId == NULL_PTR) || (payloadLen == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (len < SOMEIP_HEADER_LENGTH) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    /* Length 字段覆盖 Client ID 到载荷末尾，最小 8 字节。 */
    messageLength = SomeIp_ReadBe32(&frame[4]);
    if ((messageLength < 8UL) ||
        (messageLength > ((uint32)len - 8UL))) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    dataLength = (uint16)(messageLength - 8UL);

    if (dataLength > capacity) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if ((dataLength > 0U) && (payload == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (frame[12] != SOMEIP_PROTOCOL_VERSION) {
        return E_NOT_OK;    /* 版本不匹配：静默丢弃。 */
    }

    *serviceId = SomeIp_ReadBe16(&frame[0]);
    *methodId = SomeIp_ReadBe16(&frame[2]);
    for (i = 0U; i < dataLength; ++i) {
        payload[i] = frame[SOMEIP_HEADER_LENGTH + i];
    }
    *payloadLen = dataLength;
    return E_OK;
}

void SomeIp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_SOMEIP, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_SOMEIP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
