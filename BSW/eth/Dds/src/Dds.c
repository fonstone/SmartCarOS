/**
 * @file    Dds.c
 * @brief   Dds 实现：主题影子缓冲 + 订阅者分发。
 */

#include "Dds.h"
#include "Det.h"

/** @brief 主题状态。 */
typedef struct Dds_TopicType_tag {
    uint8   Data[DDS_MAX_SAMPLE_SIZE];
    uint16  Length;
    boolean Pending;
} Dds_TopicType;

/** @brief 订阅者表项。 */
typedef struct Dds_SubscriberType_tag {
    uint16          TopicId;
    Dds_CallbackType Callback;
    boolean         Active;
} Dds_SubscriberType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Dds_TopicType Dds_Topics[DDS_MAX_TOPICS];
static Dds_SubscriberType Dds_Subscribers[DDS_MAX_SUBSCRIBERS];
static boolean Dds_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

void Dds_Init(void)
{
    uint8 i;

    for (i = 0U; i < DDS_MAX_TOPICS; ++i) {
        Dds_Topics[i].Length = 0U;
        Dds_Topics[i].Pending = FALSE;
    }
    for (i = 0U; i < DDS_MAX_SUBSCRIBERS; ++i) {
        Dds_Subscribers[i].TopicId = 0U;
        Dds_Subscribers[i].Callback = NULL_PTR;
        Dds_Subscribers[i].Active = FALSE;
    }
    Dds_Initialized = TRUE;
}

void Dds_MainFunction(void)
{
    uint8 topic;
    uint8 subscriber;
    const Dds_TopicType *sample;

    if (Dds_Initialized == FALSE) {
        return;
    }

    for (topic = 0U; topic < DDS_MAX_TOPICS; ++topic) {
        if (Dds_Topics[topic].Pending == FALSE) {
            continue;
        }

        /* 先清标志再回调，回调内再次 Publish 不会丢失。 */
        sample = &Dds_Topics[topic];
        Dds_Topics[topic].Pending = FALSE;

        for (subscriber = 0U; subscriber < DDS_MAX_SUBSCRIBERS; ++subscriber) {
            if ((Dds_Subscribers[subscriber].Active == TRUE) &&
                (Dds_Subscribers[subscriber].TopicId == (uint16)topic)) {
                Dds_Subscribers[subscriber].Callback(sample->Data, sample->Length);
            }
        }
    }
}

Std_ReturnType Dds_Publish(uint16 topicId, const uint8 *data, uint16 len)
{
    Dds_TopicType *topic;
    uint16 i;

    if (Dds_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (topicId >= (uint16)DDS_MAX_TOPICS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (len > DDS_MAX_SAMPLE_SIZE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_TRANSMIT, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if ((len > 0U) && (data == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    topic = &Dds_Topics[topicId];
    for (i = 0U; i < len; ++i) {
        topic->Data[i] = data[i];
    }
    topic->Length = len;
    topic->Pending = TRUE;
    return E_OK;
}

Std_ReturnType Dds_Subscribe(uint16 topicId, void (*callback)(const uint8 *, uint16))
{
    uint8 i;

    if (Dds_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_INIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (topicId >= (uint16)DDS_MAX_TOPICS) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_INIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (callback == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_INIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    for (i = 0U; i < DDS_MAX_SUBSCRIBERS; ++i) {
        if ((Dds_Subscribers[i].Active == TRUE) &&
            (Dds_Subscribers[i].TopicId == topicId) &&
            (Dds_Subscribers[i].Callback == callback)) {
            return E_OK;    /* 幂等。 */
        }
    }
    for (i = 0U; i < DDS_MAX_SUBSCRIBERS; ++i) {
        if (Dds_Subscribers[i].Active == FALSE) {
            Dds_Subscribers[i].TopicId = topicId;
            Dds_Subscribers[i].Callback = callback;
            Dds_Subscribers[i].Active = TRUE;
            return E_OK;
        }
    }
    return E_NOT_OK;        /* 订阅者表已满。 */
}

Std_ReturnType Dds_Unsubscribe(uint16 topicId,
                               void (*callback)(const uint8 *, uint16))
{
    uint8 i;

    if ((topicId >= (uint16)DDS_MAX_TOPICS) || (callback == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_DEINIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    for (i = 0U; i < DDS_MAX_SUBSCRIBERS; ++i) {
        if ((Dds_Subscribers[i].Active == TRUE) &&
            (Dds_Subscribers[i].TopicId == topicId) &&
            (Dds_Subscribers[i].Callback == callback)) {
            Dds_Subscribers[i].Active = FALSE;
            Dds_Subscribers[i].Callback = NULL_PTR;
            return E_OK;
        }
    }
    return E_NOT_OK;
}

void Dds_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DDS, BSW_API_GET_VERSION_INFO, BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_DDS;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
