/**
 * @file    Dlt.c
 * @brief   Dlt 实现：32 条静态环形缓冲 + 严重级别 + 序列化输出。
 */

#include "Dlt.h"
#include "Det.h"

#include <stdarg.h>

#define DLT_RING_SIZE               ((uint8)32U)
#define DLT_TEXT_MAX                ((uint16)BSW_CFG_DLT_TEXT_MAX)
#define DLT_LEGACY_HEADER_SIZE      ((uint16)6U)
#define DLT_STANDARD_HEADER_SIZE    ((uint16)16U)
#define DLT_FRAME_MAX               ((uint16)(DLT_STANDARD_HEADER_SIZE + DLT_TEXT_MAX))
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
static boolean Dlt_StandardHeader;
static uint8 Dlt_EcuId[4];
static uint8 Dlt_FrameCounter;
static uint32 Dlt_Timestamp;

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
    Dlt_StandardHeader =
        (BSW_CFG_DLT_STANDARD_HEADER == STD_ON) ? TRUE : FALSE;
    Dlt_EcuId[0] = (uint8)'S';
    Dlt_EcuId[1] = (uint8)'C';
    Dlt_EcuId[2] = (uint8)'O';
    Dlt_EcuId[3] = (uint8)'S';
    Dlt_FrameCounter = 0U;
    Dlt_Timestamp = 0UL;
    Dlt_Initialized = TRUE;
}

void Dlt_MainFunction(void)
{
    Dlt_EntryType *entry;
    uint8 frame[DLT_FRAME_MAX + 8U];
    uint16 payloadLength;
    uint16 headerLength;
    uint16 frameLength;
    uint16 i;
    uint8 frames = 0U;

    if (Dlt_Initialized == FALSE) {
        return;
    }

    while ((Dlt_Count > 0U) && (frames < DLT_MAX_FRAMES_PER_CYCLE)) {
        entry = &Dlt_Entries[Dlt_Tail];
        headerLength = (Dlt_StandardHeader != FALSE)
                           ? DLT_STANDARD_HEADER_SIZE
                           : (uint16)0U;

        if (Dlt_StandardHeader != FALSE) {
            frame[0] = (uint8)'D';
            frame[1] = (uint8)'L';
            frame[2] = (uint8)'T';
            frame[3] = 0x01U;
            frame[4] = 0x35U;
            frame[5] = Dlt_FrameCounter;
            frame[8] = Dlt_EcuId[0];
            frame[9] = Dlt_EcuId[1];
            frame[10] = Dlt_EcuId[2];
            frame[11] = Dlt_EcuId[3];
            frame[12] = (uint8)(Dlt_Timestamp >> 24U);
            frame[13] = (uint8)(Dlt_Timestamp >> 16U);
            frame[14] = (uint8)(Dlt_Timestamp >> 8U);
            frame[15] = (uint8)(Dlt_Timestamp & 0xFFU);
            ++Dlt_FrameCounter;
            ++Dlt_Timestamp;
        } else {
            /* 兼容旧 6 字节帧头。 */
            Dlt_Timestamp++;
        }

        frame[headerLength] = (uint8)(entry->messageId & 0xFFU);
        frame[headerLength + 1U] = (uint8)((entry->messageId >> 8) & 0xFFU);
        frame[headerLength + 2U] = entry->severity;
        frame[headerLength + 3U] = entry->type;

        if (entry->type == DLT_TYPE_STRING) {
            payloadLength = entry->length;
            if (payloadLength >= DLT_TEXT_MAX) {
                payloadLength = (uint16)(DLT_TEXT_MAX - 1U);
            }
            for (i = 0U; i < payloadLength; ++i) {
                frame[headerLength + 6U + i] = (uint8)entry->text[i];
            }
        } else if (entry->type == DLT_TYPE_BINARY) {
            payloadLength = entry->length;
            if (payloadLength > DLT_TEXT_MAX) {
                payloadLength = DLT_TEXT_MAX;
            }
            for (i = 0U; i < payloadLength; ++i) {
                frame[headerLength + 6U + i] = (uint8)entry->text[i];
            }
        } else {
            payloadLength = DLT_VALUE_SIZE;
            frame[headerLength + 6U] =
                (uint8)((entry->value >> 24) & 0xFFUL);
            frame[headerLength + 7U] =
                (uint8)((entry->value >> 16) & 0xFFUL);
            frame[headerLength + 8U] =
                (uint8)((entry->value >> 8) & 0xFFUL);
            frame[headerLength + 9U] =
                (uint8)(entry->value & 0xFFUL);
        }

        frame[headerLength + 4U] = (uint8)(payloadLength & 0xFFU);
        frame[headerLength + 5U] = (uint8)((payloadLength >> 8) & 0xFFU);
        if (Dlt_StandardHeader != FALSE) {
            frame[6] = (uint8)(((payloadLength + 6U) >> 8U) & 0xFFU);
            frame[7] = (uint8)((payloadLength + 6U) & 0xFFU);
        }
        frameLength = (uint16)(headerLength + 6U + payloadLength);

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
    if ((data == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((severity < DLT_SEVERITY_FATAL) ||
        (severity > DLT_SEVERITY_VERBOSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if ((length == 0U) || (length > DLT_TEXT_MAX)) {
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

static void Dlt_PutChar(char *out, uint16 capacity, uint16 *pos, char c)
{
    if ((uint16)(*pos + 1U) < capacity) {
        out[*pos] = c;
    }
    if (*pos < capacity) {
        ++(*pos);
    }
}

#define DLT_FMT_DIGITS_MAX          ((uint16)32U)

static uint16 Dlt_UnsignedDigits(char *digits, uint64 value, uint8 base,
                                 boolean upper, uint16 minDigits)
{
    char raw[24];
    uint16 count = 0U;
    uint16 total = 0U;
    uint16 i;

    do {
        uint8 digit = (uint8)(value % (uint64)base);
        raw[count] = (digit < 10U) ? (char)('0' + digit)
                                   : (char)((upper ? 'A' : 'a') +
                                            (digit - 10U));
        ++count;
        value /= (uint64)base;
    } while ((value > 0ULL) && (count < (uint16)sizeof(raw)));

    while ((total < minDigits) && (total < DLT_FMT_DIGITS_MAX)) {
        digits[total] = '0';
        ++total;
    }
    for (i = count; i > 0U; --i) {
        if (total < DLT_FMT_DIGITS_MAX) {
            digits[total] = raw[i - 1U];
            ++total;
        }
    }
    while ((total < minDigits) && (total < DLT_FMT_DIGITS_MAX)) {
        digits[total] = '0';
        ++total;
    }
    return total;
}

static uint16 Dlt_FormatText(char *out, uint16 capacity, const char *format,
                             va_list args)
{
    uint16 pos = 0U;

    while ((*format != '\0') && ((uint16)(pos + 1U) < capacity)) {
        boolean zeroPad = FALSE;
        boolean leftAlign = FALSE;
        boolean plusSign = FALSE;
        boolean spaceSign = FALSE;
        boolean upper = FALSE;
        uint16 width = 0U;
        sint16 precision = -1;
        uint8 lengthMod = 0U;
        char digits[32];
        char sign = '\0';
        uint16 digitCount;
        uint16 contentLen;
        uint16 padCount;
        uint16 i;

        if (*format != '%') {
            out[pos] = *format;
            ++pos;
            ++format;
            continue;
        }
        ++format;
        /* flags */
        for (;;) {
            if (*format == '0') {
                zeroPad = TRUE;
            } else if (*format == '-') {
                leftAlign = TRUE;
            } else if (*format == '+') {
                plusSign = TRUE;
            } else if (*format == ' ') {
                spaceSign = TRUE;
            } else {
                break;
            }
            ++format;
        }
        if (*format == '\0') {
            break;
        }
        /* width */
        while ((*format >= '0') && (*format <= '9')) {
            if (width < 1000U) {
                width = (uint16)((width * 10U) + (uint16)(*format - '0'));
            }
            ++format;
        }
        /* precision */
        if (*format == '.') {
            ++format;
            precision = 0;
            while ((*format >= '0') && (*format <= '9')) {
                if (precision < 1000) {
                    precision = (sint16)((precision * 10) +
                                         (sint16)(*format - '0'));
                }
                ++format;
            }
        }
        /* length modifier */
        if (*format == 'l') {
            ++format;
            lengthMod = 1U;
            if (*format == 'l') {
                ++format;
                lengthMod = 2U;
            }
        } else if (*format == 'h') {
            ++format;
            if (*format == 'h') {
                ++format;
            }
        }
        if (*format == '\0') {
            break;
        }

        if ((*format == 'd') || (*format == 'i')) {
            sint64 signedValue;
            uint64 magnitude;
            boolean negative;
            if (lengthMod == 2U) {
                signedValue = (sint64)va_arg(args, long long);
            } else if (lengthMod == 1U) {
                signedValue = (sint64)va_arg(args, long);
            } else {
                signedValue = (sint64)va_arg(args, int);
            }
            negative = (signedValue < 0) ? TRUE : FALSE;
            if (negative != FALSE) {
                magnitude = (uint64)(-(signedValue + 1)) + 1ULL;
                sign = '-';
            } else {
                magnitude = (uint64)signedValue;
                if (plusSign != FALSE) {
                    sign = '+';
                } else if (spaceSign != FALSE) {
                    sign = ' ';
                }
            }
            digitCount = Dlt_UnsignedDigits(digits, magnitude, 10U, FALSE,
                                            (precision >= 0)
                                                ? (uint16)precision : 0U);
            if ((precision == 0) && (magnitude == 0ULL)) {
                digitCount = 0U;
            }
            contentLen = (uint16)(digitCount + ((sign != '\0') ? 1U : 0U));
            padCount = (width > contentLen) ? (uint16)(width - contentLen) : 0U;
            if ((leftAlign == FALSE) && (zeroPad == FALSE)) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, ' ');
                }
            }
            if (sign != '\0') {
                Dlt_PutChar(out, capacity, &pos, sign);
            }
            if ((leftAlign == FALSE) && (zeroPad != FALSE) &&
                (precision < 0)) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, '0');
                }
            }
            for (i = 0U; i < digitCount; ++i) {
                Dlt_PutChar(out, capacity, &pos, digits[i]);
            }
            if (leftAlign != FALSE) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, ' ');
                }
            }
        } else if ((*format == 'u') || (*format == 'x') ||
                   (*format == 'X')) {
            uint64 value;
            uint8 base;
            if (lengthMod == 2U) {
                value = (uint64)va_arg(args, unsigned long long);
            } else if (lengthMod == 1U) {
                value = (uint64)va_arg(args, unsigned long);
            } else {
                value = (uint64)va_arg(args, unsigned int);
            }
            upper = (*format == 'X') ? TRUE : FALSE;
            base = ((*format == 'x') || (*format == 'X')) ? 16U : 10U;
            digitCount = Dlt_UnsignedDigits(digits, value, base, upper,
                                            (precision >= 0)
                                                ? (uint16)precision : 0U);
            if ((precision == 0) && (value == 0ULL)) {
                digitCount = 0U;
            }
            contentLen = digitCount;
            padCount = (width > contentLen) ? (uint16)(width - contentLen) : 0U;
            if ((leftAlign == FALSE) && (zeroPad == FALSE)) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, ' ');
                }
            }
            if ((leftAlign == FALSE) && (zeroPad != FALSE) &&
                (precision < 0)) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, '0');
                }
            }
            for (i = 0U; i < digitCount; ++i) {
                Dlt_PutChar(out, capacity, &pos, digits[i]);
            }
            if (leftAlign != FALSE) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, ' ');
                }
            }
        } else if (*format == 's') {
            const char *text = va_arg(args, const char *);
            uint16 textLen = 0U;
            if (text == NULL_PTR) {
                text = "(null)";
            }
            while ((text[textLen] != '\0') &&
                   ((precision < 0) || (textLen < (uint16)precision))) {
                ++textLen;
            }
            padCount = (width > textLen) ? (uint16)(width - textLen) : 0U;
            if (leftAlign == FALSE) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, ' ');
                }
            }
            for (i = 0U; i < textLen; ++i) {
                Dlt_PutChar(out, capacity, &pos, text[i]);
            }
            if (leftAlign != FALSE) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, ' ');
                }
            }
        } else if (*format == 'c') {
            char c = (char)va_arg(args, int);
            padCount = (width > 1U) ? (uint16)(width - 1U) : 0U;
            if (leftAlign == FALSE) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, ' ');
                }
            }
            Dlt_PutChar(out, capacity, &pos, c);
            if (leftAlign != FALSE) {
                for (i = 0U; i < padCount; ++i) {
                    Dlt_PutChar(out, capacity, &pos, ' ');
                }
            }
        } else if (*format == '%') {
            Dlt_PutChar(out, capacity, &pos, '%');
        } else {
            Dlt_PutChar(out, capacity, &pos, '%');
            Dlt_PutChar(out, capacity, &pos, *format);
        }
        ++format;
    }
    out[(pos < capacity) ? pos : (uint16)(capacity - 1U)] = '\0';
    return (pos < capacity) ? pos : (uint16)(capacity - 1U);
}

Std_ReturnType Dlt_Log(uint8 severity, uint16 moduleId, const char *format, ...)
{
    char text[DLT_TEXT_MAX];
    uint16 length;
    va_list args;

    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (format == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((severity < DLT_SEVERITY_FATAL) || (severity > DLT_SEVERITY_VERBOSE)) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_TRANSMIT,
                       BSW_E_PARAM_VALUE);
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

Std_ReturnType Dlt_SetStandardHeader(boolean Enable)
{
    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Dlt_StandardHeader = Enable;
    return E_OK;
}

Std_ReturnType Dlt_GetStandardHeader(boolean *Enabled)
{
    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Enabled == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *Enabled = Dlt_StandardHeader;
    return E_OK;
}

Std_ReturnType Dlt_SetEcuId(const char *EcuId)
{
    uint8 i;

    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (EcuId == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < 4U; ++i) {
        Dlt_EcuId[i] = (EcuId[i] != '\0') ? (uint8)EcuId[i] : (uint8)' ';
    }
    return E_OK;
}

Std_ReturnType Dlt_GetStatistics(Dlt_StatisticsType *stats)
{
    if (Dlt_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_DLT, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (stats == NULL_PTR) {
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
