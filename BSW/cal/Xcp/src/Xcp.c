/**
 * @file    Xcp.c
 * @brief   Xcp 实现：命令分发、标定页访问、DAQ 采样与资源保护。
 *
 * 地址模型使用 32 位绝对地址：标定区映射到活动标定页，编程区映射到编程缓冲区。
 * seed/key 采用简化 LCG，服务端与客户端共享同一递推式完成解锁。
 */

#include "Xcp.h"
#include "Det.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

static boolean Xcp_Initialized;
static boolean Xcp_Connected;
static boolean Xcp_Programming;
static uint8   Xcp_UnlockedMask;
static uint8   Xcp_ActiveCalPage;
static uint8   Xcp_DaqPtrList;
static uint8   Xcp_PendingResource;
static uint32  Xcp_Mta;
static uint32  Xcp_SeedState;
static uint32  Xcp_PendingSeed;
static PduIdType Xcp_CtoPduId;
static uint8   Xcp_CalPages[XCP_CAL_PAGE_COUNT][XCP_CAL_PAGE_SIZE];
static uint8   Xcp_ProgramMemory[XCP_PROGRAM_SIZE];
static uint8   Xcp_TxBuffer[XCP_MAX_CTO];
static uint8   Xcp_DtoBuffer[XCP_MAX_DTO];
static Xcp_DaqListType Xcp_DaqLists[XCP_DAQ_LIST_COUNT];

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/** @brief GET_ID 模式 0：ASCII 标识。 */
static const uint8 Xcp_Identification[] = "SmartCarOs XCP";
/** @brief GET_ID 模式 1：文件版本。 */
static const uint8 Xcp_VersionText[] = "3.0.0";

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

#if defined(__GNUC__)
#define XCP_WEAK    __attribute__((weak))
#else
#define XCP_WEAK
#endif

XCP_WEAK Std_ReturnType Xcp_Hal_Transmit(PduIdType txPduId,
                                         const PduInfoType *pduInfoPtr)
{
    /* 主机测试无总线：仅做参数占位；目标板必须覆盖以驱动 CAN 发送。 */
    (void)txPduId;
    (void)pduInfoPtr;
    return E_OK;
}

/**
 * @brief  按小端序读取 16 位值。
 */
static uint16 Xcp_ReadU16Le(const uint8 *data)
{
    return (uint16)(((uint16)data[0]) | ((uint16)((uint16)data[1] << 8U)));
}

/**
 * @brief  按小端序读取 32 位值。
 */
static uint32 Xcp_ReadU32Le(const uint8 *data)
{
    return ((uint32)data[0])
         | ((uint32)data[1] << 8U)
         | ((uint32)data[2] << 16U)
         | ((uint32)data[3] << 24U);
}

/**
 * @brief  按小端序写入 32 位值。
 */
static void Xcp_WriteU32Le(uint8 *data, uint32 value)
{
    data[0] = (uint8)(value & 0xFFU);
    data[1] = (uint8)((value >> 8U) & 0xFFU);
    data[2] = (uint8)((value >> 16U) & 0xFFU);
    data[3] = (uint8)((value >> 24U) & 0xFFU);
}

/**
 * @brief  把绝对地址解析为模块内存储，越界返回 NULL_PTR。
 */
static uint8 *Xcp_MapMemory(uint32 address, uint8 length)
{
    uint32 offset;

    if ((address >= XCP_CAL_BASE_ADDRESS) &&
        (address < (XCP_CAL_BASE_ADDRESS + (uint32)XCP_CAL_PAGE_SIZE))) {
        offset = address - XCP_CAL_BASE_ADDRESS;
        if ((offset + (uint32)length) <= (uint32)XCP_CAL_PAGE_SIZE) {
            return &Xcp_CalPages[Xcp_ActiveCalPage][offset];
        }
        return NULL_PTR;
    }

    if ((address >= XCP_PROGRAM_BASE_ADDRESS) &&
        (address < (XCP_PROGRAM_BASE_ADDRESS + (uint32)XCP_PROGRAM_SIZE))) {
        offset = address - XCP_PROGRAM_BASE_ADDRESS;
        if ((offset + (uint32)length) <= (uint32)XCP_PROGRAM_SIZE) {
            return &Xcp_ProgramMemory[offset];
        }
        return NULL_PTR;
    }

    return NULL_PTR;
}

/**
 * @brief  从映射存储读取一段数据。
 */
static boolean Xcp_ReadMemory(uint32 address, uint8 *data, uint8 length)
{
    const uint8 *src;
    uint8 i;

    if (data == NULL_PTR) {
        return FALSE;
    }
    src = Xcp_MapMemory(address, length);
    if (src == NULL_PTR) {
        return FALSE;
    }
    for (i = 0U; i < length; ++i) {
        data[i] = src[i];
    }
    return TRUE;
}

/**
 * @brief  向映射存储写入一段数据。
 */
static boolean Xcp_WriteMemory(uint32 address, const uint8 *data, uint8 length)
{
    uint8 *dst;
    uint8 i;

    if (data == NULL_PTR) {
        return FALSE;
    }
    dst = Xcp_MapMemory(address, length);
    if (dst == NULL_PTR) {
        return FALSE;
    }
    for (i = 0U; i < length; ++i) {
        dst[i] = data[i];
    }
    return TRUE;
}

/**
 * @brief  按小端序读取映射存储中的 1..4 字节整数，越界返回 0。
 */
static uint32 Xcp_ReadMemoryValue(uint32 address, uint8 size)
{
    const uint8 *src;
    uint32 value = 0U;
    uint8 i;

    if ((size == 0U) || (size > (uint8)4U)) {
        return 0U;
    }
    src = Xcp_MapMemory(address, size);
    if (src == NULL_PTR) {
        return 0U;
    }
    for (i = 0U; i < size; ++i) {
        value |= ((uint32)src[i] << (8U * i));
    }
    return value;
}

/**
 * @brief  简化 LCG：由 seed 推导 key，seed 亦按同一递推式更新。
 */
static uint32 Xcp_NextSeed(uint32 value)
{
    return (value * (uint32)1103515245UL) + (uint32)12345UL;
}

/**
 * @brief  复位全部 DAQ 列表配置。
 */
static void Xcp_ResetDaqLists(void)
{
    uint16 listId;
    uint8 i;

    for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
        Xcp_DaqLists[listId].eventChannel = 0U;
        Xcp_DaqLists[listId].mode = 0U;
        Xcp_DaqLists[listId].prescaler = 1U;
        Xcp_DaqLists[listId].priority = 0U;
        Xcp_DaqLists[listId].entryPtr = 0U;
        Xcp_DaqLists[listId].entryCount = 0U;
        Xcp_DaqLists[listId].cycleCounter = 0U;
        Xcp_DaqLists[listId].selected = FALSE;
        Xcp_DaqLists[listId].running = FALSE;
        for (i = 0U; i < XCP_DAQ_ENTRY_COUNT; ++i) {
            Xcp_DaqLists[listId].entries[i].address = 0U;
            Xcp_DaqLists[listId].entries[i].size = 0U;
            Xcp_DaqLists[listId].entries[i].bitOffset = 0U;
            Xcp_DaqLists[listId].entries[i].used = FALSE;
            Xcp_DaqLists[listId].samples[i] = 0U;
        }
    }
}

/**
 * @brief  停止全部 DAQ 列表。
 */
static void Xcp_StopAllDaq(void)
{
    uint16 listId;

    for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
        Xcp_DaqLists[listId].running = FALSE;
        Xcp_DaqLists[listId].cycleCounter = 0U;
    }
}

/**
 * @brief  启动单个 DAQ 列表，条目为空时失败。
 */
static boolean Xcp_StartDaqList(uint16 listId)
{
    Xcp_DaqListType *list;

    if (listId >= (uint16)XCP_DAQ_LIST_COUNT) {
        return FALSE;
    }
    list = &Xcp_DaqLists[listId];
    if (list->entryCount == 0U) {
        return FALSE;
    }
    if (list->prescaler == 0U) {
        list->prescaler = 1U;
    }
    list->running = TRUE;
    list->cycleCounter = 0U;
    return TRUE;
}

/**
 * @brief  采样一个 DAQ 列表的全部已配置条目。
 */
static void Xcp_SampleList(Xcp_DaqListType *list)
{
    uint8 i;

    for (i = 0U; i < XCP_DAQ_ENTRY_COUNT; ++i) {
        if (list->entries[i].used == TRUE) {
            list->samples[i] = Xcp_ReadMemoryValue(list->entries[i].address,
                                                   list->entries[i].size);
        } else {
            list->samples[i] = 0U;
        }
    }
}

/**
 * @brief  把 DAQ 列表的采样值打包为一个 DTO 并发送。
 */
static void Xcp_SendDto(uint16 listId)
{
    Xcp_DaqListType *list;
    PduInfoType pduInfo;
    uint8 length = 0U;
    uint8 offset;
    uint8 i;
    uint8 j;

    list = &Xcp_DaqLists[listId];

    for (i = 0U; i < XCP_MAX_DTO; ++i) {
        Xcp_DtoBuffer[i] = 0U;
    }

    for (i = 0U; i < XCP_DAQ_ENTRY_COUNT; ++i) {
        if (list->entries[i].used == FALSE) {
            continue;
        }
        offset = (uint8)(list->entries[i].bitOffset / 8U);
        for (j = 0U; j < list->entries[i].size; ++j) {
            Xcp_DtoBuffer[offset + j] =
                (uint8)((list->samples[i] >> (8U * j)) & 0xFFU);
        }
        if ((uint8)(offset + list->entries[i].size) > length) {
            length = (uint8)(offset + list->entries[i].size);
        }
    }

    if (length == 0U) {
        return;
    }

    pduInfo.SduDataPtr = Xcp_DtoBuffer;
    pduInfo.SduMetaDataPtr = NULL_PTR;
    pduInfo.SduLength = (PduLengthType)length;
    (void)Xcp_Transmit((PduIdType)listId, &pduInfo);
}

/**
 * @brief  建立会话：清 DAQ 配置、锁定资源、复位 MTA。
 */
static void Xcp_StartSession(void)
{
    Xcp_Connected = TRUE;
    Xcp_Programming = FALSE;
    Xcp_UnlockedMask = 0U;
    Xcp_Mta = 0U;
    Xcp_DaqPtrList = 0U;
    Xcp_PendingSeed = 0U;
    Xcp_PendingResource = 0U;
    Xcp_ResetDaqLists();
}

/**
 * @brief  汇总当前会话状态位。
 */
static uint8 Xcp_GetSessionStatus(void)
{
    uint16 listId;
    uint8 status = 0U;

    if (Xcp_Connected == TRUE) {
        status |= XCP_STATUS_CONNECTED;
    }
    if (Xcp_Programming == TRUE) {
        status |= XCP_STATUS_PROGRAMMING;
    }
    for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
        if (Xcp_DaqLists[listId].running == TRUE) {
            status |= XCP_STATUS_DAQ_RUNNING;
            break;
        }
    }
    return status;
}

/**
 * @brief  汇总仍未解锁的资源位。
 */
static uint8 Xcp_GetProtectionStatus(void)
{
    uint8 protectedResources;

    protectedResources = (uint8)(XCP_RESOURCE_CAL_PAG | XCP_RESOURCE_DAQ |
                                 XCP_RESOURCE_PGM);
    return (uint8)(protectedResources & (uint8)(~Xcp_UnlockedMask));
}

/**
 * @brief  查询命令是否受资源保护，并给出保护位。
 */
static boolean Xcp_IsProtectedCommand(uint8 cmd, uint8 *protectMask)
{
    switch (cmd) {
    case XCP_CMD_UPLOAD:
    case XCP_CMD_SHORT_UPLOAD:
    case XCP_CMD_DOWNLOAD:
    case XCP_CMD_SHORT_DOWNLOAD:
    case XCP_CMD_SET_CAL_PAGE:
    case XCP_CMD_GET_CAL_PAGE:
        *protectMask = XCP_RESOURCE_CAL_PAG;
        return TRUE;
    case XCP_CMD_SET_DAQ_PTR:
    case XCP_CMD_WRITE_DAQ:
    case XCP_CMD_SET_DAQ_LIST_MODE:
    case XCP_CMD_START_STOP_DAQ_LIST:
    case XCP_CMD_START_STOP_SYNCH:
    case XCP_CMD_GET_DAQ_SIZE:
        *protectMask = XCP_RESOURCE_DAQ;
        return TRUE;
    case XCP_CMD_PROGRAM_START:
    case XCP_CMD_PROGRAM_CLEAR:
    case XCP_CMD_PROGRAM:
    case XCP_CMD_PROGRAM_RESET:
        *protectMask = XCP_RESOURCE_PGM;
        return TRUE;
    default:
        return FALSE;
    }
}

/**
 * @brief  发送肯定响应：PID + payload。
 */
static void Xcp_SendResponse(const uint8 *payload, uint8 length)
{
    PduInfoType pduInfo;
    uint8 txLength;
    uint8 i;

    txLength = (length == 0U) ? (uint8)1U : (uint8)(length + 1U);
    if (txLength > XCP_MAX_CTO) {
        txLength = XCP_MAX_CTO;
    }

    Xcp_TxBuffer[0] = XCP_PID_RESPONSE;
    if (payload != NULL_PTR) {
        for (i = 1U; i < txLength; ++i) {
            Xcp_TxBuffer[i] = payload[i - 1U];
        }
    }

    pduInfo.SduDataPtr = Xcp_TxBuffer;
    pduInfo.SduMetaDataPtr = NULL_PTR;
    pduInfo.SduLength = (PduLengthType)txLength;
    (void)Xcp_Transmit(Xcp_CtoPduId, &pduInfo);
}

/**
 * @brief  发送否定响应：PID(ERR) + 0xFE + 错误码。
 */
static void Xcp_SendError(uint8 errorCode)
{
    PduInfoType pduInfo;

    Xcp_TxBuffer[0] = XCP_PID_ERROR;
    Xcp_TxBuffer[1] = XCP_ERR_NEGATIVE;
    Xcp_TxBuffer[2] = errorCode;

    pduInfo.SduDataPtr = Xcp_TxBuffer;
    pduInfo.SduMetaDataPtr = NULL_PTR;
    pduInfo.SduLength = (PduLengthType)3U;
    (void)Xcp_Transmit(Xcp_CtoPduId, &pduInfo);
}

/**
 * @brief  CONNECT：建立会话并返回从站能力。
 */
static void Xcp_HandleConnect(const uint8 *cmd, uint8 length)
{
    uint8 payload[6];

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    if ((cmd[1] != (uint8)0x00U) && (cmd[1] != (uint8)0x01U)) {
        Xcp_SendError(XCP_ERR_MODE_NOT_VALID);
        return;
    }

    Xcp_StartSession();

    payload[0] = (uint8)(XCP_RESOURCE_CAL_PAG | XCP_RESOURCE_DAQ |
                         XCP_RESOURCE_PGM);
    payload[1] = (uint8)0x00U;          /* COMM_MODE_BASIC：小端、字节粒度 */
    payload[2] = XCP_MAX_CTO;
    payload[3] = XCP_MAX_DTO;
    payload[4] = XCP_PROTOCOL_VERSION;
    payload[5] = XCP_TRANSPORT_VERSION;
    Xcp_SendResponse(payload, 6U);
}

/**
 * @brief  DISCONNECT：停止 DAQ 并关闭会话。
 */
static void Xcp_HandleDisconnect(const uint8 *cmd, uint8 length)
{
    (void)cmd;
    (void)length;

    Xcp_StopAllDaq();
    Xcp_Connected = FALSE;
    Xcp_Programming = FALSE;
    Xcp_UnlockedMask = 0U;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  GET_STATUS：返回会话状态与保护状态。
 */
static void Xcp_HandleGetStatus(const uint8 *cmd, uint8 length)
{
    uint8 payload[5];

    (void)cmd;
    (void)length;

    payload[0] = Xcp_GetSessionStatus();
    payload[1] = Xcp_GetProtectionStatus();
    payload[2] = 0U;
    payload[3] = 0U;
    payload[4] = 0U;
    Xcp_SendResponse(payload, 5U);
}

/**
 * @brief  SYNCH：立即发送全部运行中 DAQ 列表的 DTO。
 */
static void Xcp_HandleSynch(const uint8 *cmd, uint8 length)
{
    uint16 listId;

    (void)cmd;
    (void)length;

    for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
        if (Xcp_DaqLists[listId].running == TRUE) {
            Xcp_SampleList(&Xcp_DaqLists[listId]);
            Xcp_SendDto(listId);
        }
    }
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  GET_ID：返回标识或版本字符串的首段。
 */
static void Xcp_HandleGetId(const uint8 *cmd, uint8 length)
{
    const uint8 *text;
    uint8 textLength;
    uint8 count;
    uint8 payload[6];
    uint8 i;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }

    if (cmd[1] == (uint8)0x00U) {
        text = Xcp_Identification;
        textLength = (uint8)(sizeof(Xcp_Identification) - 1U);
    } else if (cmd[1] == (uint8)0x01U) {
        text = Xcp_VersionText;
        textLength = (uint8)(sizeof(Xcp_VersionText) - 1U);
    } else {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }

    count = (textLength > (uint8)4U) ? (uint8)4U : textLength;
    payload[0] = cmd[1];
    payload[1] = textLength;
    for (i = 0U; i < count; ++i) {
        payload[2U + i] = text[i];
    }
    Xcp_SendResponse(payload, (uint8)(2U + count));
}

/**
 * @brief  SET_MTA：设置存储器传输地址。
 */
static void Xcp_HandleSetMta(const uint8 *cmd, uint8 length)
{
    if (length < 6U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    Xcp_Mta = Xcp_ReadU32Le(&cmd[2]);
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  UPLOAD：从 MTA 连续上载数据。
 */
static void Xcp_HandleUpload(const uint8 *cmd, uint8 length)
{
    uint8 data[XCP_MAX_CTO];
    uint8 count;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    count = cmd[1];
    if ((count == 0U) || (count > (uint8)(XCP_MAX_CTO - 2U))) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_ReadMemory(Xcp_Mta, data, count) == FALSE) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_Mta += (uint32)count;
    Xcp_SendResponse(data, count);
}

/**
 * @brief  SHORT_UPLOAD：按报文内地址上载数据，不改变 MTA。
 */
static void Xcp_HandleShortUpload(const uint8 *cmd, uint8 length)
{
    uint8 data[XCP_MAX_CTO];
    uint8 count;
    uint32 address;

    if (length < 7U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    count = cmd[1];
    address = Xcp_ReadU32Le(&cmd[3]);
    if ((count == 0U) || (count > (uint8)(XCP_MAX_CTO - 2U))) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_ReadMemory(address, data, count) == FALSE) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_SendResponse(data, count);
}

/**
 * @brief  DOWNLOAD：向 MTA 连续写入数据。
 */
static void Xcp_HandleDownload(const uint8 *cmd, uint8 length)
{
    uint8 count;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    count = cmd[1];
    if ((count == 0U) || ((uint16)(2U + (uint16)count) > (uint16)length)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_WriteMemory(Xcp_Mta, &cmd[2], count) == FALSE) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_Mta += (uint32)count;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  SHORT_DOWNLOAD：按报文内地址写入数据，不改变 MTA。
 */
static void Xcp_HandleShortDownload(const uint8 *cmd, uint8 length)
{
    uint8 count;
    uint32 address;

    if (length < 7U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    count = cmd[1];
    address = Xcp_ReadU32Le(&cmd[2]);
    if ((count == 0U) || ((uint16)(6U + (uint16)count) > (uint16)length)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_WriteMemory(address, &cmd[6], count) == FALSE) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  SET_DAQ_PTR：定位 DAQ 列表写指针。
 */
static void Xcp_HandleSetDaqPtr(const uint8 *cmd, uint8 length)
{
    uint8 listId;
    uint8 entry;

    if (length < 4U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    listId = cmd[1];
    entry = cmd[2];
    if ((listId >= XCP_DAQ_LIST_COUNT) || (entry >= XCP_DAQ_ENTRY_COUNT)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_DaqPtrList = listId;
    Xcp_DaqLists[listId].entryPtr = entry;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  WRITE_DAQ：向当前指针写入一个 DAQ 条目。
 */
static void Xcp_HandleWriteDaq(const uint8 *cmd, uint8 length)
{
    Xcp_DaqListType *list;
    Xcp_DaqEntryType *entry;
    uint8 bitOffset;
    uint8 size;
    uint32 address;

    if (length < 7U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    bitOffset = cmd[1];
    size = cmd[2];
    address = Xcp_ReadU32Le(&cmd[3]);

    if ((size == 0U) || (size > (uint8)4U)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if ((bitOffset % 8U) != 0U) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if ((uint8)((uint8)(bitOffset / 8U) + size) > XCP_MAX_DTO) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }

    list = &Xcp_DaqLists[Xcp_DaqPtrList];
    if (list->running == TRUE) {
        Xcp_SendError(XCP_ERR_DAQ_ACTIVE);
        return;
    }
    if (list->entryPtr >= XCP_DAQ_ENTRY_COUNT) {
        Xcp_SendError(XCP_ERR_DAQ_CONFIG);
        return;
    }

    entry = &list->entries[list->entryPtr];
    entry->address = address;
    entry->size = size;
    entry->bitOffset = bitOffset;
    entry->used = TRUE;

    if ((uint8)(list->entryPtr + 1U) > list->entryCount) {
        list->entryCount = (uint8)(list->entryPtr + 1U);
    }
    ++list->entryPtr;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  SET_DAQ_LIST_MODE：配置 DAQ 列表模式与事件通道。
 */
static void Xcp_HandleSetDaqListMode(const uint8 *cmd, uint8 length)
{
    Xcp_DaqListType *list;
    uint8 mode;
    uint8 prescaler;
    uint16 listId;
    uint16 eventChannel;

    if (length < 7U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    mode = cmd[1];
    listId = Xcp_ReadU16Le(&cmd[2]);
    eventChannel = Xcp_ReadU16Le(&cmd[4]);
    prescaler = cmd[6];

    if (listId >= (uint16)XCP_DAQ_LIST_COUNT) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if ((mode & (uint8)(~XCP_DAQ_MODE_ALL)) != 0U) {
        Xcp_SendError(XCP_ERR_MODE_NOT_VALID);
        return;
    }
    if (prescaler == 0U) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }

    list = &Xcp_DaqLists[listId];
    if (list->running == TRUE) {
        Xcp_SendError(XCP_ERR_DAQ_ACTIVE);
        return;
    }
    list->mode = mode;
    list->eventChannel = eventChannel;
    list->prescaler = prescaler;
    list->priority = 0U;    /* 经典 CAN 的 8 字节 CTO 不携带优先级字节 */
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  START_STOP_DAQ_LIST：启动、停止或选中一个 DAQ 列表。
 */
static void Xcp_HandleStartStopDaqList(const uint8 *cmd, uint8 length)
{
    Xcp_DaqListType *list;
    uint8 payload[1];
    uint8 mode;
    uint16 listId;

    if (length < 4U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    mode = cmd[1];
    listId = Xcp_ReadU16Le(&cmd[2]);

    if (listId >= (uint16)XCP_DAQ_LIST_COUNT) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    list = &Xcp_DaqLists[listId];

    switch (mode) {
    case XCP_START_MODE_STOP:
        list->running = FALSE;
        list->cycleCounter = 0U;
        break;
    case XCP_START_MODE_START:
        if (Xcp_StartDaqList(listId) == FALSE) {
            Xcp_SendError(XCP_ERR_DAQ_CONFIG);
            return;
        }
        break;
    case XCP_START_MODE_SELECT:
        list->selected = TRUE;
        break;
    default:
        Xcp_SendError(XCP_ERR_MODE_NOT_VALID);
        return;
    }

    payload[0] = (uint8)listId;
    Xcp_SendResponse(payload, 1U);
}

/**
 * @brief  START_STOP_SYNCH：同步启动或停止已选中的 DAQ 列表。
 */
static void Xcp_HandleStartStopSynch(const uint8 *cmd, uint8 length)
{
    uint16 listId;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }

    switch (cmd[1]) {
    case XCP_SYNCH_STOP_ALL:
        Xcp_StopAllDaq();
        break;
    case XCP_SYNCH_START_SELECTED:
        for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
            if (Xcp_DaqLists[listId].selected == TRUE) {
                (void)Xcp_StartDaqList(listId);
                Xcp_DaqLists[listId].selected = FALSE;
            }
        }
        break;
    case XCP_SYNCH_STOP_SELECTED:
        for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
            if (Xcp_DaqLists[listId].selected == TRUE) {
                Xcp_DaqLists[listId].running = FALSE;
                Xcp_DaqLists[listId].selected = FALSE;
            }
        }
        break;
    default:
        Xcp_SendError(XCP_ERR_MODE_NOT_VALID);
        return;
    }

    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  GET_DAQ_SIZE：返回列表容量与首个 PID。
 */
static void Xcp_HandleGetDaqSize(const uint8 *cmd, uint8 length)
{
    uint8 payload[4];
    uint16 listId;

    if (length < 4U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    listId = Xcp_ReadU16Le(&cmd[2]);
    if (listId >= (uint16)XCP_DAQ_LIST_COUNT) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }

    payload[0] = 0U;
    payload[1] = XCP_DAQ_ENTRY_COUNT;
    payload[2] = 0U;
    payload[3] = (uint8)listId;
    Xcp_SendResponse(payload, 4U);
}

/**
 * @brief  SET_CAL_PAGE：切换活动标定页。
 */
static void Xcp_HandleSetCalPage(const uint8 *cmd, uint8 length)
{
    uint8 page;

    if (length < 7U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    page = (uint8)(cmd[1] & (uint8)0x01U);
    if (Xcp_SetCalibrationPage(page) != E_OK) {
        Xcp_SendError(XCP_ERR_PAGE_NOT_VALID);
        return;
    }
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  GET_CAL_PAGE：返回当前活动标定页。
 */
static void Xcp_HandleGetCalPage(const uint8 *cmd, uint8 length)
{
    uint8 payload[2];

    (void)cmd;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }

    payload[0] = 0U;
    payload[1] = Xcp_ActiveCalPage;
    Xcp_SendResponse(payload, 2U);
}

/**
 * @brief  PROGRAM_START：进入编程会话。
 */
static void Xcp_HandleProgramStart(const uint8 *cmd, uint8 length)
{
    (void)cmd;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    Xcp_Programming = TRUE;
    Xcp_Mta = XCP_PROGRAM_BASE_ADDRESS;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  PROGRAM_CLEAR：擦除编程缓冲区（全部或指定范围）。
 */
static void Xcp_HandleProgramClear(const uint8 *cmd, uint8 length)
{
    uint32 address;
    uint32 offset;
    uint16 range;
    uint16 i;

    if (length < 7U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    if (Xcp_Programming == FALSE) {
        Xcp_SendError(XCP_ERR_SEQUENCE);
        return;
    }

    range = Xcp_ReadU16Le(&cmd[1]);
    address = Xcp_ReadU32Le(&cmd[3]);

    if (range == 0U) {
        for (i = 0U; i < XCP_PROGRAM_SIZE; ++i) {
            Xcp_ProgramMemory[i] = 0U;
        }
        Xcp_Mta = XCP_PROGRAM_BASE_ADDRESS;
        Xcp_SendResponse(NULL_PTR, 0U);
        return;
    }

    if ((address < XCP_PROGRAM_BASE_ADDRESS) ||
        (address >= (XCP_PROGRAM_BASE_ADDRESS + (uint32)XCP_PROGRAM_SIZE))) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    offset = address - XCP_PROGRAM_BASE_ADDRESS;
    if ((offset + (uint32)range) > (uint32)XCP_PROGRAM_SIZE) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    for (i = 0U; i < range; ++i) {
        Xcp_ProgramMemory[offset + i] = 0U;
    }
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  PROGRAM：向编程缓冲区写入一段数据。
 */
static void Xcp_HandleProgram(const uint8 *cmd, uint8 length)
{
    uint8 count;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    if (Xcp_Programming == FALSE) {
        Xcp_SendError(XCP_ERR_SEQUENCE);
        return;
    }
    count = cmd[1];
    if ((count == 0U) || ((uint16)(2U + (uint16)count) > (uint16)length)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if ((Xcp_Mta < XCP_PROGRAM_BASE_ADDRESS) ||
        ((Xcp_Mta + (uint32)count) >
         (XCP_PROGRAM_BASE_ADDRESS + (uint32)XCP_PROGRAM_SIZE))) {
        Xcp_SendError(XCP_ERR_MEMORY_OVERFLOW);
        return;
    }
    if (Xcp_WriteMemory(Xcp_Mta, &cmd[2], count) == FALSE) {
        Xcp_SendError(XCP_ERR_MEMORY_OVERFLOW);
        return;
    }
    Xcp_Mta += (uint32)count;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  PROGRAM_RESET：退出编程会话。
 */
static void Xcp_HandleProgramReset(const uint8 *cmd, uint8 length)
{
    (void)cmd;
    (void)length;

    if (Xcp_Programming == FALSE) {
        Xcp_SendError(XCP_ERR_SEQUENCE);
        return;
    }
    Xcp_Programming = FALSE;
    Xcp_Mta = 0U;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  GET_SEED：为指定资源申请解锁种子。
 */
static void Xcp_HandleGetSeed(const uint8 *cmd, uint8 length)
{
    uint8 payload[5];
    uint32 seed;

    if (length < 3U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    if ((cmd[1] != (uint8)0x00U) && (cmd[1] != (uint8)0x01U)) {
        Xcp_SendError(XCP_ERR_MODE_NOT_VALID);
        return;
    }
    if (cmd[2] > (uint8)3U) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }

    if (cmd[1] == (uint8)0x00U) {
        Xcp_SeedState = Xcp_NextSeed(Xcp_SeedState);
        seed = Xcp_SeedState;
        if (seed == 0U) {
            seed = 1U;
        }
        Xcp_PendingSeed = seed;
        Xcp_PendingResource = cmd[2];
    } else {
        seed = Xcp_PendingSeed;
    }

    payload[0] = 0U;
    Xcp_WriteU32Le(&payload[1], seed);
    Xcp_SendResponse(payload, 5U);
}

/**
 * @brief  UNLOCK：校验 seed/key 并解锁资源。
 */
static void Xcp_HandleUnlock(const uint8 *cmd, uint8 length)
{
    uint32 key;

    if (length < 6U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    if (cmd[1] != (uint8)4U) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_PendingSeed == 0U) {
        Xcp_SendError(XCP_ERR_ACCESS_LOCKED);
        return;
    }

    key = Xcp_ReadU32Le(&cmd[2]);
    if (key != Xcp_NextSeed(Xcp_PendingSeed)) {
        Xcp_PendingSeed = 0U;
        Xcp_PendingResource = 0U;
        Xcp_SendError(XCP_ERR_ACCESS_LOCKED);
        return;
    }

    Xcp_UnlockedMask = (uint8)(Xcp_UnlockedMask |
                               (uint8)((uint8)1U << Xcp_PendingResource));
    Xcp_PendingSeed = 0U;
    Xcp_PendingResource = 0U;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  命令分发：会话检查 → 资源保护 → 命令处理。
 */
static void Xcp_HandleCommand(const uint8 *cmd, uint8 length)
{
    uint8 protectMask = 0U;

    if ((Xcp_Connected == FALSE) &&
        (cmd[0] != XCP_CMD_CONNECT) &&
        (cmd[0] != XCP_CMD_GET_STATUS) &&
        (cmd[0] != XCP_CMD_GET_SEED) &&
        (cmd[0] != XCP_CMD_UNLOCK)) {
        Xcp_SendError(XCP_ERR_SEQUENCE);
        return;
    }

    if (Xcp_IsProtectedCommand(cmd[0], &protectMask) == TRUE) {
        if ((Xcp_UnlockedMask & protectMask) != protectMask) {
            Xcp_SendError(XCP_ERR_ACCESS_LOCKED);
            return;
        }
    }

    switch (cmd[0]) {
    case XCP_CMD_CONNECT:
        Xcp_HandleConnect(cmd, length);
        break;
    case XCP_CMD_DISCONNECT:
        Xcp_HandleDisconnect(cmd, length);
        break;
    case XCP_CMD_GET_STATUS:
        Xcp_HandleGetStatus(cmd, length);
        break;
    case XCP_CMD_SYNCH:
        Xcp_HandleSynch(cmd, length);
        break;
    case XCP_CMD_GET_ID:
        Xcp_HandleGetId(cmd, length);
        break;
    case XCP_CMD_GET_SEED:
        Xcp_HandleGetSeed(cmd, length);
        break;
    case XCP_CMD_UNLOCK:
        Xcp_HandleUnlock(cmd, length);
        break;
    case XCP_CMD_SET_MTA:
        Xcp_HandleSetMta(cmd, length);
        break;
    case XCP_CMD_UPLOAD:
        Xcp_HandleUpload(cmd, length);
        break;
    case XCP_CMD_SHORT_UPLOAD:
        Xcp_HandleShortUpload(cmd, length);
        break;
    case XCP_CMD_DOWNLOAD:
        Xcp_HandleDownload(cmd, length);
        break;
    case XCP_CMD_SHORT_DOWNLOAD:
        Xcp_HandleShortDownload(cmd, length);
        break;
    case XCP_CMD_SET_CAL_PAGE:
        Xcp_HandleSetCalPage(cmd, length);
        break;
    case XCP_CMD_GET_CAL_PAGE:
        Xcp_HandleGetCalPage(cmd, length);
        break;
    case XCP_CMD_SET_DAQ_PTR:
        Xcp_HandleSetDaqPtr(cmd, length);
        break;
    case XCP_CMD_WRITE_DAQ:
        Xcp_HandleWriteDaq(cmd, length);
        break;
    case XCP_CMD_SET_DAQ_LIST_MODE:
        Xcp_HandleSetDaqListMode(cmd, length);
        break;
    case XCP_CMD_START_STOP_DAQ_LIST:
        Xcp_HandleStartStopDaqList(cmd, length);
        break;
    case XCP_CMD_START_STOP_SYNCH:
        Xcp_HandleStartStopSynch(cmd, length);
        break;
    case XCP_CMD_GET_DAQ_SIZE:
        Xcp_HandleGetDaqSize(cmd, length);
        break;
    case XCP_CMD_PROGRAM_START:
        Xcp_HandleProgramStart(cmd, length);
        break;
    case XCP_CMD_PROGRAM_CLEAR:
        Xcp_HandleProgramClear(cmd, length);
        break;
    case XCP_CMD_PROGRAM:
        Xcp_HandleProgram(cmd, length);
        break;
    case XCP_CMD_PROGRAM_RESET:
        Xcp_HandleProgramReset(cmd, length);
        break;
    default:
        Xcp_SendError(XCP_ERR_CMD_UNKNOWN);
        break;
    }
}

void Xcp_Init(void)
{
    uint8 page;
    uint16 i;

    Xcp_Initialized = FALSE;
    Xcp_Connected = FALSE;
    Xcp_Programming = FALSE;
    Xcp_UnlockedMask = 0U;
    Xcp_ActiveCalPage = 0U;
    Xcp_DaqPtrList = 0U;
    Xcp_PendingResource = 0U;
    Xcp_Mta = 0U;
    Xcp_SeedState = (uint32)0x12345678UL;
    Xcp_PendingSeed = 0U;
    Xcp_CtoPduId = (PduIdType)0U;

    for (page = 0U; page < XCP_CAL_PAGE_COUNT; ++page) {
        for (i = 0U; i < XCP_CAL_PAGE_SIZE; ++i) {
            Xcp_CalPages[page][i] = 0U;
        }
    }
    for (i = 0U; i < XCP_PROGRAM_SIZE; ++i) {
        Xcp_ProgramMemory[i] = 0U;
    }

    Xcp_ResetDaqLists();
    Xcp_Initialized = TRUE;
}

void Xcp_DeInit(void)
{
    Xcp_StopAllDaq();
    Xcp_Connected = FALSE;
    Xcp_Programming = FALSE;
    Xcp_UnlockedMask = 0U;
    Xcp_Initialized = FALSE;
}

void Xcp_MainFunction(void)
{
    Xcp_DaqListType *list;
    uint16 listId;

    if (Xcp_Initialized == FALSE) {
        return;
    }

    for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
        list = &Xcp_DaqLists[listId];
        if (list->running == FALSE) {
            continue;
        }
        if (list->prescaler == 0U) {
            list->prescaler = 1U;
        }
        list->cycleCounter = (uint8)(list->cycleCounter + 1U);
        if (list->cycleCounter < list->prescaler) {
            continue;
        }
        list->cycleCounter = 0U;
        Xcp_SampleList(list);
        Xcp_SendDto(listId);
    }
}

Std_ReturnType Xcp_Transmit(PduIdType txPduId, const PduInfoType *pduInfoPtr)
{
    if (pduInfoPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (pduInfoPtr->SduDataPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (pduInfoPtr->SduLength == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    return Xcp_Hal_Transmit(txPduId, pduInfoPtr);
}

void Xcp_RxIndication(PduIdType rxPduId, const PduInfoType *pduInfoPtr)
{
    uint8 length;

    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_UNINIT);
        return;
    }
    if ((pduInfoPtr == NULL_PTR) || (pduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_POINTER);
        return;
    }
    if (pduInfoPtr->SduLength < 2U) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RX_INDICATION,
                       BSW_E_PARAM_LENGTH);
        return;
    }
    if (pduInfoPtr->SduDataPtr[0] != XCP_PID_COMMAND) {
        return;     /* 响应/事件报文不属于从站处理范围 */
    }

    length = (uint8)(pduInfoPtr->SduLength - 1U);
    if (length > (uint8)(XCP_MAX_CTO - 1U)) {
        length = (uint8)(XCP_MAX_CTO - 1U);
    }
    Xcp_CtoPduId = rxPduId;
    Xcp_HandleCommand(&pduInfoPtr->SduDataPtr[1], length);
}

Std_ReturnType Xcp_Connect(void)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_INIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Xcp_StartSession();
    return E_OK;
}

Std_ReturnType Xcp_Disconnect(void)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_DEINIT, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Xcp_StopAllDaq();
    Xcp_Connected = FALSE;
    Xcp_Programming = FALSE;
    Xcp_UnlockedMask = 0U;
    return E_OK;
}

Std_ReturnType Xcp_SetCalibrationPage(uint8 page)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (page >= XCP_CAL_PAGE_COUNT) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    Xcp_ActiveCalPage = page;
    return E_OK;
}

Std_ReturnType Xcp_ReadCalibration(uint32 address, uint8 *data, uint8 length)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (length == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Xcp_ReadMemory(address, data, length) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType Xcp_WriteCalibration(uint32 address, const uint8 *data,
                                    uint8 length)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (data == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (length == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Xcp_WriteMemory(address, data, length) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType Xcp_StartDaq(uint16 listId)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (listId >= (uint16)XCP_DAQ_LIST_COUNT) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (Xcp_StartDaqList(listId) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType Xcp_StopDaq(uint16 listId)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (listId >= (uint16)XCP_DAQ_LIST_COUNT) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    Xcp_DaqLists[listId].running = FALSE;
    Xcp_DaqLists[listId].cycleCounter = 0U;
    return E_OK;
}

uint32 Xcp_GetDaqSample(uint16 listId, uint8 index)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return 0U;
    }
    if ((listId >= (uint16)XCP_DAQ_LIST_COUNT) ||
        (index >= XCP_DAQ_ENTRY_COUNT)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return 0U;
    }
    return Xcp_DaqLists[listId].samples[index];
}

void Xcp_GetVersionInfo(Std_VersionInfoType *versioninfo)
{
    if (versioninfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    versioninfo->vendorID = SMARTCAROS_VENDOR_ID;
    versioninfo->moduleID = BSW_MODULE_ID_XCP;
    versioninfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    versioninfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    versioninfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
