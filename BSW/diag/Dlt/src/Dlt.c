/**
 * @file    Dlt.c
 * @brief   Dlt 实现：32 条静态环形缓冲 + 严重级别 + 序列化输出。
 */

#include "Dlt.h"
#include "Det.h"

#include <stdarg.h>

#define DLT_RING_SIZE               ((uint8)32U)
#define DLT_TEXT_MAX                ((uint16)32U)
#define DLT_FRAME_HEADER_SIZE       ((uint16)6U)
#define DLT_FRAME_MAX               ((uint16)(DLT_FRAME_HEADER_SIZE + DLT_TEXT_MAX))
#define DLT_VALUE_SIZE              ((uint16)4U)
#define DLT_MAX_FRAMES_PER_CYCLE    ((uint8)4U)

/** @brief 环形缓冲中的一条日志记录。 */
typedef struct Dlt_EntryType_tag {
    uint16 messageId;
    uint8  severity;
    uint8  type;
    uint16 length;
    uint32 value;
    char   text[DLT_TEXT_MAX];
} Dlt_EntryType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static Dlt_EntryType Dlt_Entries[DLT_RING_SIZE];
static uint8  Dlt_Head;
static uint8  Dlt_Tail;
static uint8  Dlt_Count;
static uint8  Dlt_SeverityThreshold;
static uint32 Dlt_TotalMessages;
static uint32 Dlt_LostMessages;
static uint32 Dlt_OutputFrames;
static uint32 Dlt_FilteredMessages;
static boolean Dlt_Initialized;

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  把一条记录压入环形缓冲，满时丢弃最旧记录。
 */
static Std_ReturnType Dlt_Push(uint8 type, uint16 messageId, uint8 severity,
                               uint32 value, const char *text, uint16 length)
{
    Dlt_EntryType *entry;
    uint16 i;
    uint16 copyLimit;

    if (severity > Dlt_SeverityThreshold) {
        ++Dlt_FilteredMessages;
        return E_OK;
    }
    if (Dlt_Count >= DLT_RING_SIZE) {
        Dlt_Tail = (uint8)((Dlt_Tail + 1U) % DLT_RING_SIZE);
        --Dlt_Count;
        ++Dlt_LostMessages;
    }

    entry = &Dlt_Entries[Dlt_Head];
    entry->messageId = messageId;
    entry->severity = severity;
    entry->type = type;
    entry->length = length;
    entry->value = value;
    for (i = 0U; i < DLT_TEXT_MAX; ++i) {
        entry->text[i] = '\0';
    }
    if (text != NULL_PTR) {
        copyLimit = (type == DLT_TYPE_BINARY)
                        ? (uint16)DLT_TEXT_MAX
                        : (uint16)(DLT_TEXT_MAX - 1U);
        for (i = 0U; (i < length) && (i < copyLimit); ++i) {
            entry->text[i] = text[i];
        }
    }

    Dlt_Head = (uint8)((Dlt_Head + 1U) % DLT_RING_SIZE);
    ++Dlt_Count;
    ++Dlt_TotalMessages;

    return E_OK;
}

void Dlt_Init(void)
{
    uint8 i;

    for (i = 0U; i < DLT_RING_SIZE; ++i) {
        Dlt_Entries[i].messageId = 0U;
        Dlt_Entries[i].severity = DLT_SEVERITY_INFO;
        Dlt_Entries[i].type = DLT_TYPE_LOG;
        Dlt_Entries[i].length = 0U;
        Dlt_Entries[i].value = 0UL;
    }
    Dlt_Head = 0U;
    Dlt_Tail = 0U;
    Dlt_Count = 0U;
    Dlt_SeverityThreshold = DLT_SEVERITY_VERBOSE;
    Dlt_TotalMessages = 0UL;
    Dlt_LostMessages = 0UL;
    Dlt_OutputFrames = 0UL;
    Dlt_FilteredMessages = 0UL;
    Dlt_Initialized = TRUE;
}

void Dlt_MainFunction(void)
{
    Dlt_EntryType *entry;
    uint8 frame[DLT_FRAME_MAX];
    uint16 payloadLength;
    uint16 frameLength;
    uint16 i;
    uint8 frames = 0U;

    if (Dlt_Initialized == FALSE) {
        return;
    }

    while ((Dlt_Count > 0U) && (frames < DLT_MAX_FRAMES_PER_CYCLE)) {
        entry = &Dlt_Entries[Dlt_Tail];

        frame[0] = (uint8)(entry->messageId & 0xFFU);
        frame[1] = (uint8)((entry->messageId >> 8) & 0xFFU);
        frame[2] = entry->severity;
        frame[3] = entry->type;

        if (entry->type == DLT_TYPE_STRING) {
            payloadLength = entry->length;
            if (payloadLength >= DLT_TEXT_MAX) {
                payloadLength = (uint16)(DLT_TEXT_MAX - 1U);
            }
            for (i = 0U; i < payloadLength; ++i) {
                frame[DLT_FRAME_HEADER_SIZE + i] = (uint8)entry->text[i];
            }
        } else if (entry->type == DLT_TYPE_BINARY) {
            payloadLength = entry->length;
            if (payloadLength > DLT_TEXT_MAX) {
                payloadLength = DLT_TEXT_MAX;
            }
            for (i = 0U; i < payloadLength; ++i) {
                frame[DLT_FRAME_HEADER_SIZE + i] = (uint8)entry->text[i];
            }
        } else {
            payloadLength = DLT_VALUE_SIZE;
            frame[DLT_FRAME_HEADER_SIZE] =
                (uint8)((entry->value >> 24) & 0xFFUL);
            frame[DLT_FRAME_HEADER_SIZE + 1U] =
                (uint8)((entry->value >> 16) & 0xFFUL);
            frame[DLT_FRAME_HEADER_SIZE + 2U] =
                (uint8)((entry->value >> 8) & 0xFFUL);
            frame[DLT_FRAME_HEADER_SIZE + 3U] =
                (uint8)(entry->value & 0xFFUL);
        }

        frame[4] = (uint8)(payloadLength & 0xFFU);
        frame[5] = (uint8)((payloadLength >> 8) & 0xFFU);
        frameLength = (uint16)(DLT_FRAME_HEADER_SIZE + payloadLength);

        Dlt_Hal_Output(frame, frameLength);
        ++Dlt_OutputFrames;

        Dlt_Tail = (uint8)((Dlt_Tail + 1U) % DLT_RING_SIZE);
        --Dlt_Count;
        ++frames;
    }
}

Std_ReturnType Dlt_SendLog(uint16 messageId, uint32 value)
{
    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }

    return Dlt_Push(DLT_TYPE_LOG, messageId, DLT_SEVERITY_INFO, value,
                    NULL_PTR, 0U);
}

Std_ReturnType Dlt_SendLogLevel(uint16 messageId, uint8 severity, uint32 value)
{
    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((severity < DLT_SEVERITY_FATAL) || (severity > DLT_SEVERITY_VERBOSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }

    return Dlt_Push(DLT_TYPE_LOG, messageId, severity, value, NULL_PTR, 0U);
}

Std_ReturnType Dlt_SendString(uint16 messageId, const char *text)
{
    uint16 length = 0U;

    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (text == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }

    while ((text[length] != '\0') && (length < (uint16)(DLT_TEXT_MAX - 1U))) {
        ++length;
    }

    return Dlt_Push(DLT_TYPE_STRING, messageId, DLT_SEVERITY_INFO, 0UL,
                    text, length);
}

Std_ReturnType Dlt_SendBinary(uint16 messageId, uint8 severity,
                              const uint8 *data, uint16 length)
{
    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((data == NULL_PTR) || (severity < DLT_SEVERITY_FATAL) ||
        (severity > DLT_SEVERITY_VERBOSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((length == 0U) || (length > (uint16)DLT_TEXT_MAX)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    return Dlt_Push(DLT_TYPE_BINARY, messageId, severity, 0UL,
                    (const char *)data, length);
}

Std_ReturnType Dlt_SetSeverityThreshold(uint8 severity)
{
    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((severity < DLT_SEVERITY_FATAL) ||
        (severity > DLT_SEVERITY_VERBOSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    Dlt_SeverityThreshold = severity;
    return E_OK;
}

uint8 Dlt_GetSeverityThreshold(void)
{
    return Dlt_SeverityThreshold;
}

static uint16 Dlt_AppendUnsigned(char *out, uint16 pos, uint16 capacity,
                                 uint32 value, uint8 base)
{
    char digits[16];
    uint8 count = 0U;

    do {
        uint8 digit = (uint8)(value % (uint32)base);
        digits[count] = (digit < 10U) ? (char)('0' + digit)
                                      : (char)('a' + (digit - 10U));
        ++count;
        value /= (uint32)base;
    } while ((value > 0UL) && (count < 16U));

    while ((count > 0U) && ((uint16)(pos + 1U) < capacity)) {
        --count;
        out[pos] = digits[count];
        ++pos;
    }
    return pos;
}

static uint16 Dlt_FormatText(char *out, uint16 capacity, const char *format,
                             va_list args)
{
    uint16 pos = 0U;

    while ((*format != '\0') && ((uint16)(pos + 1U) < capacity)) {
        if (*format != '%') {
            out[pos] = *format;
            ++pos;
            ++format;
            continue;
        }
        ++format;
        if (*format == 'd') {
            sint32 signedValue = (sint32)va_arg(args, int);
            uint32 value;
            if (signedValue < 0) {
                out[pos] = '-';
                ++pos;
                value = (uint32)0U - (uint32)signedValue;
            } else {
                value = (uint32)signedValue;
            }
            pos = Dlt_AppendUnsigned(out, pos, capacity, value, 10U);
        } else if ((*format == 'u') || (*format == 'x')) {
            uint32 value = (uint32)va_arg(args, unsigned int);
            pos = Dlt_AppendUnsigned(out, pos, capacity, value,
                                     (*format == 'x') ? 16U : 10U);
        } else if (*format == 's') {
            const char *text = va_arg(args, const char *);
            if (text == NULL_PTR) {
                text = "(null)";
            }
            while ((*text != '\0') && ((uint16)(pos + 1U) < capacity)) {
                out[pos] = *text;
                ++pos;
                ++text;
            }
        } else if (*format == 'c') {
            out[pos] = (char)va_arg(args, int);
            ++pos;
        } else if (*format == '%') {
            out[pos] = '%';
            ++pos;
        } else if (*format == '\0') {
            break;
        } else {
            out[pos] = '%';
            ++pos;
            if ((uint16)(pos + 1U) < capacity) {
                out[pos] = *format;
                ++pos;
            }
        }
        if (*format != '\0') {
            ++format;
        }
    }
    out[pos] = '\0';
    return pos;
}

Std_ReturnType Dlt_Log(uint8 severity, uint16 moduleId, const char *format, ...)
{
    char text[DLT_TEXT_MAX];
    uint16 length;
    va_list args;

    if ((Dlt_Initialized == FALSE) || (format == NULL_PTR) ||
        (severity < DLT_SEVERITY_FATAL) || (severity > DLT_SEVERITY_VERBOSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    va_start(args, format);
    length = Dlt_FormatText(text, (uint16)DLT_TEXT_MAX, format, args);
    va_end(args);
    return Dlt_Push(DLT_TYPE_STRING, moduleId, severity, 0UL, text, length);
}

uint32 Dlt_GetLostCount(void)
{
    return Dlt_LostMessages;
}

boolean Dlt_IsInitialized(void)
{
    return Dlt_Initialized;
}

Std_ReturnType Dlt_GetStatistics(Dlt_StatisticsType *stats)
{
    if ((Dlt_Initialized == FALSE) || (stats == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    stats->TotalMessages = Dlt_TotalMessages;
    stats->LostMessages = Dlt_LostMessages;
    stats->PendingMessages = (uint32)Dlt_Count;
    stats->OutputFrames = Dlt_OutputFrames;
    stats->FilteredMessages = Dlt_FilteredMessages;
    return E_OK;
}

uint32 Dlt_GetMessageCount(void)
{
    return Dlt_TotalMessages;
}

void Dlt_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_DLT;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#if defined(__GNUC__)
__attribute__((weak))
#endif
void Dlt_Hal_Output(const uint8 *data, uint16 len)
{
    (void)data;
    (void)len;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
