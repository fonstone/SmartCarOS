/**
 * @file    Xcp.c
 * @brief   Xcp 实现：CAN/Ethernet 传输、会话与资源保护、标定读写、
 *          DAQ 周期/事件采集、PGM A/B 双区编程与统计。
 *
 * 地址模型使用 32 位绝对地址 + 地址扩展段：标定区映射到活动标定页，
 * 编程区映射到 A/B 双区（编程期间读暂存区，提交后切换有效区），
 * 其他可观测变量区通过 Xcp_RegisterMemoryRegion 静态注册。
 */

#include "Xcp.h"
#include "Det.h"
#include "Dlt.h"

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/** @brief 内存区域注册项。 */
typedef struct Xcp_MemoryRegionType_tag {
    uint32          base;
    uint32          length;
    uint8          *pMemory;
    Xcp_AddrExtType addrExt;
    boolean         writable;
    boolean         used;
} Xcp_MemoryRegionType;

#define XCP_DLT_EVENT_ERROR     ((uint16)0x0600U)

static boolean Xcp_Initialized;
static boolean Xcp_Connected;
static boolean Xcp_Programming;
static boolean Xcp_ProgramVerified;
static boolean Xcp_DiagLock;
static uint8   Xcp_UnlockedMask;
static uint8   Xcp_ActiveCalPage;
static uint8   Xcp_ProgramActiveBank;
static uint8   Xcp_DaqPtrList;
static uint8   Xcp_PendingResource;
static Xcp_TransportType Xcp_Transport;
static Xcp_AddrExtType Xcp_MtaAddrExt;
static uint32  Xcp_Mta;
static uint32  Xcp_SeedState;
static uint32  Xcp_PendingSeed;
static uint32  Xcp_TimeBaseMs;
static PduIdType Xcp_CtoPduId;
static uint8   Xcp_CalPages[XCP_CAL_PAGE_COUNT][XCP_CAL_PAGE_SIZE];
static uint8   Xcp_ProgramBanks[2][XCP_PROGRAM_SIZE];
static uint8   Xcp_TxBuffer[XCP_MAX_FRAME_LEN];
static uint8   Xcp_RxBuffer[XCP_MAX_FRAME_LEN];
static uint8   Xcp_DtoBuffer[XCP_MAX_FRAME_LEN];
static uint8   Xcp_DataBuffer[XCP_MAX_FRAME_LEN];
static Xcp_DaqListType Xcp_DaqLists[XCP_DAQ_LIST_COUNT];
static Xcp_MemoryRegionType Xcp_MemoryRegions[BSW_CFG_XCP_MAX_MEM_REGION];
static Xcp_StatisticsType Xcp_Statistics;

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
    /* 主机测试无总线：仅做参数占位；目标板必须覆盖以驱动 CAN/以太网发送。 */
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
 * @brief  当前传输层最大帧长（字节）。
 */
static uint16 Xcp_TransportMaxFrame(void)
{
    return (Xcp_Transport == XCP_TRANSPORT_ETH)
               ? XCP_MAX_FRAME_LEN : (uint16)XCP_MAX_CTO;
}

/**
 * @brief  当前传输层在 CONNECT 响应中上报的 MAX_CTO 字节值。
 */
static uint8 Xcp_TransportMaxCtoReport(void)
{
    return (Xcp_Transport == XCP_TRANSPORT_ETH) ? (uint8)255U : XCP_MAX_CTO;
}

/**
 * @brief  当前传输层在 CONNECT 响应中上报的 MAX_DTO 字节值。
 */
static uint8 Xcp_TransportMaxDtoReport(void)
{
    return (Xcp_Transport == XCP_TRANSPORT_ETH) ? (uint8)255U : XCP_MAX_DTO;
}

/**
 * @brief  当前传输层 DTO 容量。
 */
static uint16 Xcp_TransportMaxDto(void)
{
    return (Xcp_Transport == XCP_TRANSPORT_ETH)
               ? XCP_MAX_FRAME_LEN : (uint16)XCP_MAX_DTO;
}

/**
 * @brief  查当前内存映射（标定页/编程 A/B 区/注册只读或可写区域）。
 * @param  pProtected 可选：写只读区域时输出 TRUE。
 */
static uint8 *Xcp_LookupMemory(uint32 address, uint32 length,
                               Xcp_AddrExtType addrExt, boolean forWrite,
                               boolean *pProtected)
{
    uint32 offset;
    uint8 i;
    uint8 bank;

    if (pProtected != NULL_PTR) {
        *pProtected = FALSE;
    }
    if (length == 0U) {
        return NULL_PTR;
    }

    if ((address >= XCP_CAL_BASE_ADDRESS) &&
        (address < (XCP_CAL_BASE_ADDRESS + (uint32)XCP_CAL_PAGE_SIZE))) {
        if (addrExt != 0U) {
            return NULL_PTR;
        }
        offset = address - XCP_CAL_BASE_ADDRESS;
        if ((offset + length) <= (uint32)XCP_CAL_PAGE_SIZE) {
            return &Xcp_CalPages[Xcp_ActiveCalPage][offset];
        }
        return NULL_PTR;
    }

    if ((address >= XCP_PROGRAM_BASE_ADDRESS) &&
        (address < (XCP_PROGRAM_BASE_ADDRESS + (uint32)XCP_PROGRAM_SIZE))) {
        if (addrExt != 0U) {
            return NULL_PTR;
        }
        offset = address - XCP_PROGRAM_BASE_ADDRESS;
        if ((offset + length) > (uint32)XCP_PROGRAM_SIZE) {
            return NULL_PTR;
        }
        bank = (Xcp_Programming == TRUE)
                   ? (uint8)(Xcp_ProgramActiveBank ^ 1U)
                   : Xcp_ProgramActiveBank;
        return &Xcp_ProgramBanks[bank][offset];
    }

    for (i = 0U; i < (uint8)BSW_CFG_XCP_MAX_MEM_REGION; ++i) {
        if ((Xcp_MemoryRegions[i].used == TRUE) &&
            (Xcp_MemoryRegions[i].addrExt == addrExt) &&
            (address >= Xcp_MemoryRegions[i].base) &&
            (address < (Xcp_MemoryRegions[i].base +
                        Xcp_MemoryRegions[i].length))) {
            offset = address - Xcp_MemoryRegions[i].base;
            if ((offset + length) > Xcp_MemoryRegions[i].length) {
                return NULL_PTR;
            }
            if ((forWrite == TRUE) &&
                (Xcp_MemoryRegions[i].writable == FALSE)) {
                if (pProtected != NULL_PTR) {
                    *pProtected = TRUE;
                }
                return NULL_PTR;
            }
            return &Xcp_MemoryRegions[i].pMemory[offset];
        }
    }
    return NULL_PTR;
}

/**
 * @brief  从映射存储读取数据。
 */
static boolean Xcp_ReadMemoryExt(uint32 address, Xcp_AddrExtType addrExt,
                                 uint8 *data, uint32 length)
{
    uint8 *src;
    uint32 i;

    if (data == NULL_PTR) {
        return FALSE;
    }
    src = Xcp_LookupMemory(address, length, addrExt, FALSE, NULL_PTR);
    if (src == NULL_PTR) {
        return FALSE;
    }
    for (i = 0U; i < length; ++i) {
        data[i] = src[i];
    }
    return TRUE;
}

/**
 * @brief  向映射存储写入数据（只读区域返回 FALSE 并输出保护标志）。
 */
static boolean Xcp_WriteMemoryExt(uint32 address, Xcp_AddrExtType addrExt,
                                  const uint8 *data, uint32 length,
                                  boolean *pProtected)
{
    uint8 *dst;
    uint32 i;

    if (pProtected != NULL_PTR) {
        *pProtected = FALSE;
    }
    if (data == NULL_PTR) {
        return FALSE;
    }
    dst = Xcp_LookupMemory(address, length, addrExt, TRUE, pProtected);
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
static uint32 Xcp_ReadMemoryValue(uint32 address, uint8 size,
                                  Xcp_AddrExtType addrExt)
{
    uint8 *src;
    uint32 value = 0U;
    uint8 i;

    if ((size == 0U) || (size > (uint8)4U)) {
        return 0U;
    }
    src = Xcp_LookupMemory(address, (uint32)size, addrExt, FALSE, NULL_PTR);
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
 * @brief  计算编程区 CRC32（IEEE 802.3 反射多项式）。
 */
static uint32 Xcp_Crc32(const uint8 *data, uint32 length)
{
    uint32 crc = 0xFFFFFFFFUL;
    uint32 i;
    uint8 bit;

    for (i = 0U; i < length; ++i) {
        crc ^= (uint32)data[i];
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x01UL) != 0UL) {
                crc = (uint32)((crc >> 1U) ^ 0xEDB88320UL);
            } else {
                crc = (uint32)(crc >> 1U);
            }
        }
    }
    return (uint32)(crc ^ 0xFFFFFFFFUL);
}

/**
 * @brief  清零缓冲区。
 */
static void Xcp_MemZero(uint8 *dst, uint32 length)
{
    uint32 i;

    for (i = 0U; i < length; ++i) {
        dst[i] = 0U;
    }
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
        Xcp_DaqLists[listId].cycleTimeMs = 0U;
        Xcp_DaqLists[listId].cycleTimerMs = 0U;
        Xcp_DaqLists[listId].enableTimestamp = FALSE;
        Xcp_DaqLists[listId].periodicEnabled = TRUE;
        Xcp_DaqLists[listId].timestamp = 0U;
        for (i = 0U; i < XCP_DAQ_ENTRY_COUNT; ++i) {
            Xcp_DaqLists[listId].entries[i].address = 0U;
            Xcp_DaqLists[listId].entries[i].size = 0U;
            Xcp_DaqLists[listId].entries[i].bitOffset = 0U;
            Xcp_DaqLists[listId].entries[i].used = FALSE;
            Xcp_DaqLists[listId].entries[i].addrExt = 0U;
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
        Xcp_DaqLists[listId].cycleTimerMs = 0U;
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
    list->cycleTimerMs = 0U;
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
            list->samples[i] = Xcp_ReadMemoryValue(
                list->entries[i].address, list->entries[i].size,
                list->entries[i].addrExt);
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
    uint16 length = 0U;
    uint16 maxDto;
    uint16 offset;
    uint8 i;
    uint8 j;

    list = &Xcp_DaqLists[listId];
    maxDto = Xcp_TransportMaxDto();

    /* 先计算打包区间，避免整帧清零。 */
    for (i = 0U; i < XCP_DAQ_ENTRY_COUNT; ++i) {
        if (list->entries[i].used == FALSE) {
            continue;
        }
        offset = (uint16)((uint16)list->entries[i].bitOffset / 8U);
        if ((uint16)(offset + (uint16)list->entries[i].size) > maxDto) {
            return;
        }
        if ((uint16)(offset + (uint16)list->entries[i].size) > length) {
            length = (uint16)(offset + (uint16)list->entries[i].size);
        }
    }
    if (length == 0U) {
        return;
    }
    Xcp_MemZero(Xcp_DtoBuffer, (uint32)length);

    for (i = 0U; i < XCP_DAQ_ENTRY_COUNT; ++i) {
        if (list->entries[i].used == FALSE) {
            continue;
        }
        offset = (uint16)((uint16)list->entries[i].bitOffset / 8U);
        for (j = 0U; j < list->entries[i].size; ++j) {
            Xcp_DtoBuffer[offset + j] =
                (uint8)((list->samples[i] >> (8U * j)) & 0xFFU);
        }
    }

    list->timestamp = Xcp_TimeBaseMs;
    if (list->enableTimestamp == TRUE) {
        if (((uint32)length + (uint32)XCP_DAQ_TIMESTAMP_LEN) <=
            (uint32)maxDto) {
            Xcp_WriteU32Le(&Xcp_DtoBuffer[length], list->timestamp);
            length = (uint16)(length + (uint16)XCP_DAQ_TIMESTAMP_LEN);
        } else {
            return;
        }
    }

    pduInfo.SduDataPtr = Xcp_DtoBuffer;
    pduInfo.SduMetaDataPtr = NULL_PTR;
    pduInfo.SduLength = (PduLengthType)length;
    if (Xcp_Transmit((PduIdType)listId, &pduInfo) == E_OK) {
        ++Xcp_Statistics.DaqFrames;
    }
}

/**
 * @brief  建立会话：清 DAQ 配置、锁定资源、复位 MTA。
 */
static void Xcp_StartSession(void)
{
    Xcp_Connected = TRUE;
    Xcp_Programming = FALSE;
    Xcp_ProgramVerified = FALSE;
    Xcp_UnlockedMask = 0U;
    Xcp_Mta = 0U;
    Xcp_MtaAddrExt = 0U;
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
 * @brief  汇总仍未解锁的资源位（含诊断互斥锁）。
 */
static uint8 Xcp_GetProtectionStatusInternal(void)
{
    uint8 protectedResources;
    uint8 status;

    protectedResources = (uint8)(XCP_RESOURCE_CAL_PAG | XCP_RESOURCE_DAQ |
                                 XCP_RESOURCE_PGM);
    status = (uint8)(protectedResources & (uint8)(~Xcp_UnlockedMask));
    if (Xcp_DiagLock == TRUE) {
        status = (uint8)(status | XCP_RESOURCE_CAL_PAG | XCP_RESOURCE_PGM);
    }
    return status;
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
    case XCP_CMD_PROGRAM_VERIFY:
        *protectMask = XCP_RESOURCE_PGM;
        return TRUE;
    default:
        return FALSE;
    }
}

/**
 * @brief  发送肯定响应：PID + payload。
 */
static void Xcp_SendResponse(const uint8 *payload, uint16 length)
{
    PduInfoType pduInfo;
    uint16 txLength;
    uint16 maxFrame;
    uint16 i;

    maxFrame = Xcp_TransportMaxFrame();
    txLength = (uint16)(length + 1U);
    if (txLength > maxFrame) {
        txLength = maxFrame;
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
    if (Xcp_Transmit(Xcp_CtoPduId, &pduInfo) == E_OK) {
        ++Xcp_Statistics.TxResponses;
    }
}

/**
 * @brief  发送否定响应：PID(ERR) + 0xFE + 错误码，并记录 DLT 诊断日志。
 */
static void Xcp_SendError(uint8 errorCode)
{
    PduInfoType pduInfo;

    ++Xcp_Statistics.TxErrors;
    if (Dlt_IsInitialized() == TRUE) {
        (void)Dlt_SendLog(XCP_DLT_EVENT_ERROR, (uint32)errorCode);
    }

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
static void Xcp_HandleConnect(const uint8 *cmd, uint16 length)
{
    uint8 payload[6];

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    if (Xcp_Connected == TRUE) {
        Xcp_SendError(XCP_ERR_CMD_UNKNOWN);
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
    payload[2] = Xcp_TransportMaxCtoReport();
    payload[3] = Xcp_TransportMaxDtoReport();
    payload[4] = XCP_PROTOCOL_VERSION;
    payload[5] = XCP_TRANSPORT_VERSION;
    Xcp_SendResponse(payload, 6U);
}

/**
 * @brief  DISCONNECT：停止 DAQ 并关闭会话。
 */
static void Xcp_HandleDisconnect(const uint8 *cmd, uint16 length)
{
    (void)cmd;
    (void)length;

    Xcp_StopAllDaq();
    Xcp_Connected = FALSE;
    Xcp_Programming = FALSE;
    Xcp_ProgramVerified = FALSE;
    Xcp_UnlockedMask = 0U;
    Xcp_PendingSeed = 0U;
    Xcp_PendingResource = 0U;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  GET_STATUS：返回会话状态与保护状态。
 */
static void Xcp_HandleGetStatus(const uint8 *cmd, uint16 length)
{
    uint8 payload[5];

    (void)cmd;
    (void)length;

    payload[0] = Xcp_GetSessionStatus();
    payload[1] = Xcp_GetProtectionStatusInternal();
    payload[2] = 0U;
    payload[3] = 0U;
    payload[4] = 0U;
    Xcp_SendResponse(payload, 5U);
}

/**
 * @brief  SYNCH：立即发送全部运行中 DAQ 列表的 DTO。
 */
static void Xcp_HandleSynch(const uint8 *cmd, uint16 length)
{
    uint16 listId;

    (void)cmd;
    (void)length;

    for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
        if (Xcp_DaqLists[listId].running == TRUE) {
            Xcp_SampleList(&Xcp_DaqLists[listId]);
            Xcp_SendDto(listId);
            ++Xcp_Statistics.DaqTriggered;
        }
    }
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  GET_ID：返回标识或版本字符串的首段。
 */
static void Xcp_HandleGetId(const uint8 *cmd, uint16 length)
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
    Xcp_SendResponse(payload, (uint16)(2U + count));
}

/**
 * @brief  SET_MTA：设置存储器传输地址（支持标准 7 字节扩展布局与 6 字节兼容布局）。
 */
static void Xcp_HandleSetMta(const uint8 *cmd, uint16 length)
{
    if (length >= 7U) {
        Xcp_MtaAddrExt = cmd[2];
        Xcp_Mta = Xcp_ReadU32Le(&cmd[3]);
    } else if (length >= 6U) {
        Xcp_MtaAddrExt = 0U;
        Xcp_Mta = Xcp_ReadU32Le(&cmd[2]);
    } else {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  UPLOAD：从 MTA 连续上载数据。
 */
static void Xcp_HandleUpload(const uint8 *cmd, uint16 length)
{
    uint16 count;
    uint16 maxPayload;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    count = (uint16)cmd[1];
    maxPayload = (uint16)(Xcp_TransportMaxFrame() - 2U);
    if ((count == 0U) || (count > maxPayload)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_ReadMemoryExt(Xcp_Mta, Xcp_MtaAddrExt, Xcp_DataBuffer,
                          (uint32)count) == FALSE) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_Mta += (uint32)count;
    Xcp_SendResponse(Xcp_DataBuffer, count);
}

/**
 * @brief  SHORT_UPLOAD：按报文内地址上载数据，不改变 MTA。
 */
static void Xcp_HandleShortUpload(const uint8 *cmd, uint16 length)
{
    uint16 count;
    uint16 maxPayload;
    uint32 address;

    if (length < 7U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    count = (uint16)cmd[1];
    address = Xcp_ReadU32Le(&cmd[3]);
    maxPayload = (uint16)(Xcp_TransportMaxFrame() - 2U);
    if ((count == 0U) || (count > maxPayload)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_ReadMemoryExt(address, 0U, Xcp_DataBuffer,
                          (uint32)count) == FALSE) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_SendResponse(Xcp_DataBuffer, count);
}

/**
 * @brief  DOWNLOAD：向 MTA 连续写入数据。
 */
static void Xcp_HandleDownload(const uint8 *cmd, uint16 length)
{
    uint16 count;
    boolean protectedRegion = FALSE;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    count = (uint16)cmd[1];
    if ((count == 0U) || ((uint32)2U + (uint32)count > (uint32)length)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_WriteMemoryExt(Xcp_Mta, Xcp_MtaAddrExt, &cmd[2],
                           (uint32)count, &protectedRegion) == FALSE) {
        Xcp_SendError((protectedRegion == TRUE) ? XCP_ERR_WRITE_PROTECTED
                                                : XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_Mta += (uint32)count;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  SHORT_DOWNLOAD：按报文内地址写入数据，不改变 MTA。
 */
static void Xcp_HandleShortDownload(const uint8 *cmd, uint16 length)
{
    uint16 count;
    uint32 address;
    boolean protectedRegion = FALSE;

    if (length < 7U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    count = (uint16)cmd[1];
    address = Xcp_ReadU32Le(&cmd[2]);
    if ((count == 0U) || ((uint32)6U + (uint32)count > (uint32)length)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_WriteMemoryExt(address, 0U, &cmd[6], (uint32)count,
                           &protectedRegion) == FALSE) {
        Xcp_SendError((protectedRegion == TRUE) ? XCP_ERR_WRITE_PROTECTED
                                                : XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  SET_DAQ_PTR：定位 DAQ 列表写指针。
 */
static void Xcp_HandleSetDaqPtr(const uint8 *cmd, uint16 length)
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
static void Xcp_HandleWriteDaq(const uint8 *cmd, uint16 length)
{
    Xcp_DaqListType *list;
    Xcp_DaqEntryType *entry;
    uint8 bitOffset;
    uint8 size;
    uint32 address;
    uint16 maxDto;

    if (length < 7U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    bitOffset = cmd[1];
    size = cmd[2];
    address = Xcp_ReadU32Le(&cmd[3]);
    maxDto = Xcp_TransportMaxDto();

    if ((size == 0U) || (size > (uint8)4U)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if ((bitOffset % 8U) != 0U) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if ((uint16)((uint16)(bitOffset / 8U) + (uint16)size) > maxDto) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if (Xcp_LookupMemory(address, (uint32)size, 0U, FALSE, NULL_PTR) ==
        NULL_PTR) {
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
    entry->addrExt = 0U;

    if ((uint8)(list->entryPtr + 1U) > list->entryCount) {
        list->entryCount = (uint8)(list->entryPtr + 1U);
    }
    ++list->entryPtr;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  SET_DAQ_LIST_MODE：配置 DAQ 列表模式与事件通道。
 */
static void Xcp_HandleSetDaqListMode(const uint8 *cmd, uint16 length)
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
static void Xcp_HandleStartStopDaqList(const uint8 *cmd, uint16 length)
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
        list->cycleTimerMs = 0U;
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
static void Xcp_HandleStartStopSynch(const uint8 *cmd, uint16 length)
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
static void Xcp_HandleGetDaqSize(const uint8 *cmd, uint16 length)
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
static void Xcp_HandleSetCalPage(const uint8 *cmd, uint16 length)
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
static void Xcp_HandleGetCalPage(const uint8 *cmd, uint16 length)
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
 * @brief  写入暂存编程区（不做资源校验，由调用方保证权限）。
 */
static Std_ReturnType Xcp_ProgramWriteStaging(uint32 address, const uint8 *data,
                                              uint32 length)
{
    uint32 offset;
    uint8 stagingBank;
    uint32 i;

    if ((data == NULL_PTR) || (length == 0U) ||
        (address < XCP_PROGRAM_BASE_ADDRESS) ||
        (address >= (XCP_PROGRAM_BASE_ADDRESS + (uint32)XCP_PROGRAM_SIZE))) {
        return E_NOT_OK;
    }
    offset = address - XCP_PROGRAM_BASE_ADDRESS;
    if ((offset + length) > (uint32)XCP_PROGRAM_SIZE) {
        return E_NOT_OK;
    }
    stagingBank = (uint8)(Xcp_ProgramActiveBank ^ 1U);
    for (i = 0U; i < length; ++i) {
        Xcp_ProgramBanks[stagingBank][offset + i] = data[i];
    }
    return E_OK;
}

/**
 * @brief  擦除暂存编程区（地址 0/长度 0 表示全片）。
 */
static Std_ReturnType Xcp_ProgramClearStaging(uint32 address, uint32 length)
{
    uint32 offset;
    uint8 stagingBank;
    uint32 i;

    stagingBank = (uint8)(Xcp_ProgramActiveBank ^ 1U);
    if ((address == 0U) && (length == 0U)) {
        for (i = 0U; i < (uint32)XCP_PROGRAM_SIZE; ++i) {
            Xcp_ProgramBanks[stagingBank][i] = 0U;
        }
        Xcp_Mta = XCP_PROGRAM_BASE_ADDRESS;
        Xcp_MtaAddrExt = 0U;
        return E_OK;
    }
    if ((address < XCP_PROGRAM_BASE_ADDRESS) ||
        (address >= (XCP_PROGRAM_BASE_ADDRESS + (uint32)XCP_PROGRAM_SIZE))) {
        return E_NOT_OK;
    }
    offset = address - XCP_PROGRAM_BASE_ADDRESS;
    if ((offset + length) > (uint32)XCP_PROGRAM_SIZE) {
        return E_NOT_OK;
    }
    for (i = 0U; i < length; ++i) {
        Xcp_ProgramBanks[stagingBank][offset + i] = 0U;
    }
    return E_OK;
}

/**
 * @brief  内部进入编程模式。
 */
static void Xcp_ProgramStartInternal(void)
{
    uint8 stagingBank = (uint8)(Xcp_ProgramActiveBank ^ 1U);
    uint32 i;

    for (i = 0U; i < (uint32)XCP_PROGRAM_SIZE; ++i) {
        Xcp_ProgramBanks[stagingBank][i] = 0U;
    }
    Xcp_Programming = TRUE;
    Xcp_ProgramVerified = FALSE;
    Xcp_Mta = XCP_PROGRAM_BASE_ADDRESS;
    Xcp_MtaAddrExt = 0U;
    /* 标定与编程模式互斥：进入编程模式后锁定 CAL 资源。 */
    Xcp_UnlockedMask = (uint8)(Xcp_UnlockedMask &
                               (uint8)(~XCP_RESOURCE_CAL_PAG));
}

/**
 * @brief  内部校验暂存区 CRC32。
 */
static boolean Xcp_ProgramVerifyInternal(uint32 expectedCrc)
{
    uint8 stagingBank = (uint8)(Xcp_ProgramActiveBank ^ 1U);
    uint32 crc;

    crc = Xcp_Crc32(&Xcp_ProgramBanks[stagingBank][0],
                    (uint32)XCP_PROGRAM_SIZE);
    ++Xcp_Statistics.VerifyOps;
    if (crc == expectedCrc) {
        Xcp_ProgramVerified = TRUE;
        return TRUE;
    }
    return FALSE;
}

/**
 * @brief  PROGRAM_START：进入编程会话。
 */
static void Xcp_HandleProgramStart(const uint8 *cmd, uint16 length)
{
    (void)cmd;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    Xcp_ProgramStartInternal();
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  PROGRAM_CLEAR：擦除暂存编程缓冲区（全部或指定范围）。
 */
static void Xcp_HandleProgramClear(const uint8 *cmd, uint16 length)
{
    uint32 address;
    uint16 range;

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
        (void)Xcp_ProgramClearStaging(0U, 0U);
        Xcp_SendResponse(NULL_PTR, 0U);
        return;
    }
    if (Xcp_ProgramClearStaging(address, (uint32)range) != E_OK) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  PROGRAM：向暂存编程区写入一段数据。
 */
static void Xcp_HandleProgram(const uint8 *cmd, uint16 length)
{
    uint16 count;

    if (length < 2U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    if (Xcp_Programming == FALSE) {
        Xcp_SendError(XCP_ERR_SEQUENCE);
        return;
    }
    count = (uint16)cmd[1];
    if ((count == 0U) || ((uint32)2U + (uint32)count > (uint32)length)) {
        Xcp_SendError(XCP_ERR_OUT_OF_RANGE);
        return;
    }
    if ((Xcp_Mta < XCP_PROGRAM_BASE_ADDRESS) ||
        ((Xcp_Mta + (uint32)count) >
         (XCP_PROGRAM_BASE_ADDRESS + (uint32)XCP_PROGRAM_SIZE))) {
        Xcp_SendError(XCP_ERR_MEMORY_OVERFLOW);
        return;
    }
    if (Xcp_ProgramWriteStaging(Xcp_Mta, &cmd[2], (uint32)count) != E_OK) {
        Xcp_SendError(XCP_ERR_MEMORY_OVERFLOW);
        return;
    }
    Xcp_Mta += (uint32)count;
    ++Xcp_Statistics.ProgramOps;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  PROGRAM_VERIFY：按期望 CRC32 校验暂存编程区。
 */
static void Xcp_HandleProgramVerify(const uint8 *cmd, uint16 length)
{
    uint32 expectedCrc;

    if (length < 5U) {
        Xcp_SendError(XCP_ERR_CMD_SYNTAX);
        return;
    }
    if (Xcp_Programming == FALSE) {
        Xcp_SendError(XCP_ERR_SEQUENCE);
        return;
    }
    expectedCrc = Xcp_ReadU32Le(&cmd[1]);
    if (Xcp_ProgramVerifyInternal(expectedCrc) == FALSE) {
        Xcp_SendError(XCP_ERR_VERIFY);
        return;
    }
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  PROGRAM_RESET：退出编程会话并切换有效区（旧有效区保留）。
 */
static void Xcp_HandleProgramReset(const uint8 *cmd, uint16 length)
{
    (void)cmd;
    (void)length;

    if (Xcp_Programming == FALSE) {
        Xcp_SendError(XCP_ERR_SEQUENCE);
        return;
    }
    Xcp_ProgramActiveBank = (uint8)(Xcp_ProgramActiveBank ^ 1U);
    Xcp_Programming = FALSE;
    Xcp_ProgramVerified = FALSE;
    Xcp_Mta = 0U;
    Xcp_MtaAddrExt = 0U;
    Xcp_SendResponse(NULL_PTR, 0U);
}

/**
 * @brief  GET_SEED：为指定资源申请解锁种子。
 */
static void Xcp_HandleGetSeed(const uint8 *cmd, uint16 length)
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
static void Xcp_HandleUnlock(const uint8 *cmd, uint16 length)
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
        ++Xcp_Statistics.UnlockFails;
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
 * @brief  命令分发：会话检查 → 资源/互斥保护 → 命令处理。
 */
static void Xcp_HandleCommand(const uint8 *cmd, uint16 length)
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
        if (Xcp_DiagLock == TRUE) {
            ++Xcp_Statistics.ProtectedRejects;
            Xcp_SendError(XCP_ERR_ACCESS_LOCKED);
            return;
        }
        if ((Xcp_Programming == TRUE) &&
            ((protectMask & XCP_RESOURCE_CAL_PAG) != 0U)) {
            ++Xcp_Statistics.ProtectedRejects;
            Xcp_SendError(XCP_ERR_ACCESS_LOCKED);
            return;
        }
        if ((Xcp_UnlockedMask & protectMask) != protectMask) {
            ++Xcp_Statistics.ProtectedRejects;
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
    case XCP_CMD_PROGRAM_VERIFY:
        Xcp_HandleProgramVerify(cmd, length);
        break;
    default:
        Xcp_SendError(XCP_ERR_CMD_UNKNOWN);
        break;
    }
}

/**
 * @brief  处理接收帧（按指定传输层做长度校验与会话分发）。
 */
static void Xcp_ProcessRx(Xcp_TransportType transport, PduIdType rxPduId,
                          const PduInfoType *pduInfoPtr, uint8 apiId)
{
    uint16 maxLen;
    uint16 length;
    uint16 i;

    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, apiId, BSW_E_PARAM_UNINIT);
        return;
    }
    if ((pduInfoPtr == NULL_PTR) || (pduInfoPtr->SduDataPtr == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, apiId, BSW_E_PARAM_POINTER);
        return;
    }
    maxLen = (transport == XCP_TRANSPORT_CAN)
                 ? (uint16)XCP_MAX_CTO : XCP_MAX_FRAME_LEN;
    if ((pduInfoPtr->SduLength < 2U) ||
        (pduInfoPtr->SduLength > maxLen)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, apiId, BSW_E_PARAM_LENGTH);
        return;
    }
    if (pduInfoPtr->SduDataPtr[0] != XCP_PID_COMMAND) {
        return;     /* 响应/事件报文不属于从站处理范围 */
    }

    length = (uint16)(pduInfoPtr->SduLength - 1U);
    for (i = 0U; i < length; ++i) {
        Xcp_RxBuffer[i] = pduInfoPtr->SduDataPtr[1U + i];
    }
    Xcp_CtoPduId = rxPduId;
    ++Xcp_Statistics.RxCommands;
    Xcp_HandleCommand(Xcp_RxBuffer, length);
}

/*==============================================================================
 * 公开接口
 *============================================================================*/

void Xcp_Init(void)
{
    uint8 page;
    uint32 i;

    Xcp_Initialized = FALSE;
    Xcp_Connected = FALSE;
    Xcp_Programming = FALSE;
    Xcp_ProgramVerified = FALSE;
    Xcp_DiagLock = FALSE;
    Xcp_UnlockedMask = 0U;
    Xcp_ActiveCalPage = 0U;
    Xcp_ProgramActiveBank = 0U;
    Xcp_DaqPtrList = 0U;
    Xcp_PendingResource = 0U;
    Xcp_Transport = XCP_TRANSPORT_CAN;
    Xcp_MtaAddrExt = 0U;
    Xcp_Mta = 0U;
    Xcp_SeedState = (uint32)0x12345678UL;
    Xcp_PendingSeed = 0U;
    Xcp_TimeBaseMs = 0U;
    Xcp_CtoPduId = (PduIdType)0U;

    for (page = 0U; page < XCP_CAL_PAGE_COUNT; ++page) {
        for (i = 0U; i < (uint32)XCP_CAL_PAGE_SIZE; ++i) {
            Xcp_CalPages[page][i] = 0U;
        }
    }
    for (i = 0U; i < (uint32)XCP_PROGRAM_SIZE; ++i) {
        Xcp_ProgramBanks[0][i] = 0U;
        Xcp_ProgramBanks[1][i] = 0U;
    }
    Xcp_MemZero(Xcp_TxBuffer, (uint32)XCP_MAX_FRAME_LEN);
    Xcp_MemZero(Xcp_RxBuffer, (uint32)XCP_MAX_FRAME_LEN);
    Xcp_MemZero(Xcp_DtoBuffer, (uint32)XCP_MAX_FRAME_LEN);
    Xcp_MemZero(Xcp_DataBuffer, (uint32)XCP_MAX_FRAME_LEN);
    for (i = 0U; i < (uint32)BSW_CFG_XCP_MAX_MEM_REGION; ++i) {
        Xcp_MemoryRegions[i].base = 0U;
        Xcp_MemoryRegions[i].length = 0U;
        Xcp_MemoryRegions[i].pMemory = NULL_PTR;
        Xcp_MemoryRegions[i].addrExt = 0U;
        Xcp_MemoryRegions[i].writable = FALSE;
        Xcp_MemoryRegions[i].used = FALSE;
    }
    Xcp_Statistics.RxCommands = 0U;
    Xcp_Statistics.TxResponses = 0U;
    Xcp_Statistics.TxErrors = 0U;
    Xcp_Statistics.DaqFrames = 0U;
    Xcp_Statistics.DaqTriggered = 0U;
    Xcp_Statistics.ProgramOps = 0U;
    Xcp_Statistics.VerifyOps = 0U;
    Xcp_Statistics.UnlockFails = 0U;
    Xcp_Statistics.ProtectedRejects = 0U;

    Xcp_ResetDaqLists();
    Xcp_Initialized = TRUE;
}

void Xcp_DeInit(void)
{
    Xcp_StopAllDaq();
    Xcp_Connected = FALSE;
    Xcp_Programming = FALSE;
    Xcp_ProgramVerified = FALSE;
    Xcp_UnlockedMask = 0U;
    Xcp_DiagLock = FALSE;
    Xcp_PendingSeed = 0U;
    Xcp_PendingResource = 0U;
    Xcp_ClearMemoryRegions();
    Xcp_Initialized = FALSE;
}

void Xcp_MainFunction(void)
{
    Xcp_DaqListType *list;
    uint16 listId;
    uint16 step;

    if (Xcp_Initialized == FALSE) {
        return;
    }

    step = (uint16)BSW_CFG_MAIN_FUNCTION_PERIOD_MS;
    Xcp_TimeBaseMs += (uint32)step;

    for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
        list = &Xcp_DaqLists[listId];
        if (list->running == FALSE) {
            continue;
        }
        if (list->cycleTimeMs > 0U) {
            if (list->periodicEnabled == FALSE) {
                continue;
            }
            list->cycleTimerMs = (uint16)(list->cycleTimerMs + step);
            if (list->cycleTimerMs >= list->cycleTimeMs) {
                list->cycleTimerMs = (uint16)(list->cycleTimerMs -
                                              list->cycleTimeMs);
                Xcp_SampleList(list);
                Xcp_SendDto(listId);
            }
            continue;
        }
        if (list->periodicEnabled == FALSE) {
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
    if ((pduInfoPtr->SduLength == 0U) ||
        (pduInfoPtr->SduLength > Xcp_TransportMaxFrame())) {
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
    Xcp_ProcessRx(Xcp_Transport, rxPduId, pduInfoPtr, BSW_API_RX_INDICATION);
}

void Xcp_CanRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    Xcp_ProcessRx(XCP_TRANSPORT_CAN, RxPduId, PduInfoPtr,
                  BSW_API_RX_INDICATION);
}

void Xcp_EthRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    Xcp_ProcessRx(XCP_TRANSPORT_ETH, RxPduId, PduInfoPtr,
                  BSW_API_RX_INDICATION);
}

void XcpCan_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    Xcp_ProcessRx(XCP_TRANSPORT_CAN, RxPduId, PduInfoPtr,
                  BSW_API_RX_INDICATION);
}

void XcpEth_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr)
{
    Xcp_ProcessRx(XCP_TRANSPORT_ETH, RxPduId, PduInfoPtr,
                  BSW_API_RX_INDICATION);
}

Std_ReturnType Xcp_SetTransport(Xcp_TransportType transport)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((transport != XCP_TRANSPORT_CAN) && (transport != XCP_TRANSPORT_ETH)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    Xcp_Transport = transport;
    return E_OK;
}

Std_ReturnType Xcp_GetTransport(Xcp_TransportType *pTransport)
{
    if (pTransport == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pTransport = Xcp_Transport;
    return E_OK;
}

/**
 * @brief  按指定传输层发送原始报文。
 */
static Std_ReturnType Xcp_SendOnTransport(Xcp_TransportType transport,
                                          const uint8 *pData, uint16 Len)
{
    PduInfoType pduInfo;
    uint16 maxLen = (transport == XCP_TRANSPORT_CAN)
                        ? (uint16)XCP_MAX_CTO : XCP_MAX_FRAME_LEN;

    if (pData == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Len == 0U) || (Len > maxLen)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    pduInfo.SduDataPtr = (uint8 *)pData;
    pduInfo.SduMetaDataPtr = NULL_PTR;
    pduInfo.SduLength = (PduLengthType)Len;
    return Xcp_Hal_Transmit(Xcp_CtoPduId, &pduInfo);
}

Std_ReturnType XcpCan_Send(const uint8 *pData, uint16 Len)
{
    return Xcp_SendOnTransport(XCP_TRANSPORT_CAN, pData, Len);
}

Std_ReturnType XcpEth_Send(const uint8 *pData, uint16 Len)
{
    return Xcp_SendOnTransport(XCP_TRANSPORT_ETH, pData, Len);
}

Std_ReturnType Xcp_TransportSend(const uint8 *pData, uint16 Len)
{
    return Xcp_SendOnTransport(Xcp_Transport, pData, Len);
}

Std_ReturnType Xcp_RegisterMemoryRegion(uint32 BaseAddress, uint32 Length,
                                        uint8 *pMemory, boolean Writable,
                                        Xcp_AddrExtType AddrExt)
{
    uint8 i;
    uint8 freeIndex = 0xFFU;

    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((pMemory == NULL_PTR) || (Length == 0U) ||
        ((BaseAddress + Length) < BaseAddress)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    for (i = 0U; i < (uint8)BSW_CFG_XCP_MAX_MEM_REGION; ++i) {
        if ((Xcp_MemoryRegions[i].used == TRUE) &&
            (Xcp_MemoryRegions[i].base == BaseAddress) &&
            (Xcp_MemoryRegions[i].addrExt == AddrExt)) {
            Xcp_MemoryRegions[i].length = Length;
            Xcp_MemoryRegions[i].pMemory = pMemory;
            Xcp_MemoryRegions[i].writable = Writable;
            return E_OK;
        }
        if ((Xcp_MemoryRegions[i].used == FALSE) &&
            (freeIndex == 0xFFU)) {
            freeIndex = i;
        }
    }
    if (freeIndex == 0xFFU) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    Xcp_MemoryRegions[freeIndex].base = BaseAddress;
    Xcp_MemoryRegions[freeIndex].length = Length;
    Xcp_MemoryRegions[freeIndex].pMemory = pMemory;
    Xcp_MemoryRegions[freeIndex].addrExt = AddrExt;
    Xcp_MemoryRegions[freeIndex].writable = Writable;
    Xcp_MemoryRegions[freeIndex].used = TRUE;
    return E_OK;
}

Std_ReturnType Xcp_UnregisterMemoryRegion(uint32 BaseAddress)
{
    uint8 i;

    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    for (i = 0U; i < (uint8)BSW_CFG_XCP_MAX_MEM_REGION; ++i) {
        if ((Xcp_MemoryRegions[i].used == TRUE) &&
            (Xcp_MemoryRegions[i].base == BaseAddress)) {
            Xcp_MemoryRegions[i].used = FALSE;
            return E_OK;
        }
    }
    BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE, BSW_E_PARAM_ID);
    return E_NOT_OK;
}

void Xcp_ClearMemoryRegions(void)
{
    uint8 i;

    for (i = 0U; i < (uint8)BSW_CFG_XCP_MAX_MEM_REGION; ++i) {
        Xcp_MemoryRegions[i].used = FALSE;
        Xcp_MemoryRegions[i].pMemory = NULL_PTR;
    }
}

Std_ReturnType Xcp_MemoryRead(uint32 Address, Xcp_AddrExtType AddrExt,
                              uint8 *pData, uint16 Length)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((pData == NULL_PTR) || (Length == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_ReadMemoryExt(Address, AddrExt, pData, (uint32)Length) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType Xcp_MemoryWrite(uint32 Address, Xcp_AddrExtType AddrExt,
                               const uint8 *pData, uint16 Length)
{
    boolean protectedRegion = FALSE;

    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((pData == NULL_PTR) || (Length == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_WriteMemoryExt(Address, AddrExt, pData, (uint32)Length,
                           &protectedRegion) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       (protectedRegion == TRUE) ? BSW_E_ACCESS_DENIED
                                                 : BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType Xcp_SetMta(uint32 Address, Xcp_AddrExtType AddrExt)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Xcp_Mta = Address;
    Xcp_MtaAddrExt = AddrExt;
    return E_OK;
}

Std_ReturnType Xcp_GetMta(uint32 *pAddress, Xcp_AddrExtType *pAddrExt)
{
    if ((pAddress == NULL_PTR) || (pAddrExt == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pAddress = Xcp_Mta;
    *pAddrExt = Xcp_MtaAddrExt;
    return E_OK;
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
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_DEINIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Xcp_StopAllDaq();
    Xcp_Connected = FALSE;
    Xcp_Programming = FALSE;
    Xcp_ProgramVerified = FALSE;
    Xcp_UnlockedMask = 0U;
    Xcp_PendingSeed = 0U;
    Xcp_PendingResource = 0U;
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

Std_ReturnType Xcp_GetCalibrationPage(uint8 *pPage)
{
    if (pPage == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pPage = Xcp_ActiveCalPage;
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
    if (Xcp_ReadMemoryExt(address, 0U, data, (uint32)length) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType Xcp_WriteCalibration(uint32 address, const uint8 *data,
                                    uint8 length)
{
    boolean protectedRegion = FALSE;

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
    if (Xcp_WriteMemoryExt(address, 0U, data, (uint32)length,
                           &protectedRegion) == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       (protectedRegion == TRUE) ? BSW_E_ACCESS_DENIED
                                                 : BSW_E_PARAM_VALUE);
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
    Xcp_DaqLists[listId].cycleTimerMs = 0U;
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

Std_ReturnType Xcp_ConfigureDaqList(uint16 ListId,
                                    const Xcp_DaqListConfigType *pConfig)
{
    Xcp_DaqListType *list;

    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (ListId >= (uint16)XCP_DAQ_LIST_COUNT) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (pConfig->prescaler == 0U) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    list = &Xcp_DaqLists[ListId];
    if (list->running == TRUE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    list->cycleTimeMs = pConfig->cycleTimeMs;
    list->eventChannel = pConfig->eventChannel;
    list->prescaler = pConfig->prescaler;
    list->priority = pConfig->priority;
    list->enableTimestamp = pConfig->enableTimestamp;
    list->periodicEnabled = (pConfig->cycleTimeMs > 0U) ? TRUE : FALSE;
    list->cycleTimerMs = 0U;
    list->cycleCounter = 0U;
    return E_OK;
}

Std_ReturnType Xcp_GetDaqListConfig(uint16 ListId,
                                    Xcp_DaqListConfigType *pConfig)
{
    const Xcp_DaqListType *list;

    if (pConfig == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (ListId >= (uint16)XCP_DAQ_LIST_COUNT) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    list = &Xcp_DaqLists[ListId];
    pConfig->cycleTimeMs = list->cycleTimeMs;
    pConfig->eventChannel = list->eventChannel;
    pConfig->prescaler = list->prescaler;
    pConfig->priority = list->priority;
    pConfig->enableTimestamp = list->enableTimestamp;
    return E_OK;
}

Std_ReturnType Xcp_DaqSetEntry(uint16 ListId, uint8 EntryIndex,
                               uint32 Address, uint8 Size, uint8 BitOffset,
                               Xcp_AddrExtType AddrExt)
{
    Xcp_DaqListType *list;
    Xcp_DaqEntryType *entry;
    uint16 maxDto;

    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((ListId >= (uint16)XCP_DAQ_LIST_COUNT) ||
        (EntryIndex >= XCP_DAQ_ENTRY_COUNT)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if ((Size == 0U) || (Size > (uint8)4U) ||
        ((BitOffset % 8U) != 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    maxDto = Xcp_TransportMaxDto();
    if ((uint16)((uint16)(BitOffset / 8U) + (uint16)Size) > maxDto) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    if (Xcp_LookupMemory(Address, (uint32)Size, AddrExt, FALSE, NULL_PTR) ==
        NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    list = &Xcp_DaqLists[ListId];
    if (list->running == TRUE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    entry = &list->entries[EntryIndex];
    entry->address = Address;
    entry->size = Size;
    entry->bitOffset = BitOffset;
    entry->used = TRUE;
    entry->addrExt = AddrExt;
    if ((uint8)(EntryIndex + 1U) > list->entryCount) {
        list->entryCount = (uint8)(EntryIndex + 1U);
    }
    return E_OK;
}

void Xcp_Daq_TriggerEvent(uint8 EventChannel)
{
    uint16 listId;

    if (Xcp_Initialized == FALSE) {
        return;
    }
    for (listId = 0U; listId < (uint16)XCP_DAQ_LIST_COUNT; ++listId) {
        if ((Xcp_DaqLists[listId].running == TRUE) &&
            ((uint16)EventChannel == Xcp_DaqLists[listId].eventChannel)) {
            Xcp_SampleList(&Xcp_DaqLists[listId]);
            Xcp_SendDto(listId);
            ++Xcp_Statistics.DaqTriggered;
        }
    }
}

Std_ReturnType Xcp_ProgramStart(void)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((Xcp_UnlockedMask & XCP_RESOURCE_PGM) != XCP_RESOURCE_PGM) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_ACCESS_DENIED);
        return E_NOT_OK;
    }
    Xcp_ProgramStartInternal();
    return E_OK;
}

Std_ReturnType Xcp_ProgramClear(uint32 Address, uint32 Length)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Xcp_Programming == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (Xcp_ProgramClearStaging(Address, Length) != E_OK) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    return E_OK;
}

Std_ReturnType Xcp_ProgramData(const uint8 *pData, uint8 Length)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((pData == NULL_PTR) || (Length == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Programming == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    if (Xcp_ProgramWriteStaging(Xcp_Mta, pData, (uint32)Length) != E_OK) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_TRANSMIT,
                       BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    Xcp_Mta += (uint32)Length;
    ++Xcp_Statistics.ProgramOps;
    return E_OK;
}

Std_ReturnType Xcp_ProgramVerify(uint32 ExpectedCrc, boolean *pValid)
{
    if (pValid == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Xcp_Programming == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    *pValid = Xcp_ProgramVerifyInternal(ExpectedCrc);
    return (*pValid == TRUE) ? E_OK : E_NOT_OK;
}

Std_ReturnType Xcp_ProgramReset(void)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Xcp_Programming == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_STATE);
        return E_NOT_OK;
    }
    Xcp_ProgramActiveBank = (uint8)(Xcp_ProgramActiveBank ^ 1U);
    Xcp_Programming = FALSE;
    Xcp_ProgramVerified = FALSE;
    Xcp_Mta = 0U;
    Xcp_MtaAddrExt = 0U;
    return E_OK;
}

Std_ReturnType Xcp_ProgramRead(uint32 Address, boolean Staging,
                               uint8 *pData, uint16 Length)
{
    uint32 offset;
    uint8 bank;
    uint16 i;

    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((pData == NULL_PTR) || (Length == 0U)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if ((Address < XCP_PROGRAM_BASE_ADDRESS) ||
        (Address >= (XCP_PROGRAM_BASE_ADDRESS + (uint32)XCP_PROGRAM_SIZE))) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE, BSW_E_PARAM_VALUE);
        return E_NOT_OK;
    }
    offset = Address - XCP_PROGRAM_BASE_ADDRESS;
    if ((offset + (uint32)Length) > (uint32)XCP_PROGRAM_SIZE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_RECEIVE, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    bank = (Staging == TRUE)
               ? (uint8)(Xcp_ProgramActiveBank ^ 1U) : Xcp_ProgramActiveBank;
    for (i = 0U; i < Length; ++i) {
        pData[i] = Xcp_ProgramBanks[bank][offset + i];
    }
    return E_OK;
}

Std_ReturnType Xcp_GetProgramStatus(boolean *pProgramming, boolean *pVerified,
                                    uint8 *pActiveBank)
{
    if ((pProgramming == NULL_PTR) || (pVerified == NULL_PTR) ||
        (pActiveBank == NULL_PTR)) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pProgramming = Xcp_Programming;
    *pVerified = Xcp_ProgramVerified;
    *pActiveBank = Xcp_ProgramActiveBank;
    return E_OK;
}

Std_ReturnType Xcp_GetProtectionStatus(uint8 *pMask)
{
    if (pMask == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pMask = Xcp_GetProtectionStatusInternal();
    return E_OK;
}

Std_ReturnType Xcp_GetSessionState(uint8 *pState)
{
    if (pState == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (Xcp_Programming == TRUE) {
        *pState = XCP_SESSION_PGM_ACTIVE;
    } else if (Xcp_Connected == TRUE) {
        *pState = XCP_SESSION_CONNECTED;
    } else {
        *pState = XCP_SESSION_DISCONNECTED;
    }
    return E_OK;
}

Std_ReturnType Xcp_GetStatistics(Xcp_StatisticsType *pStats)
{
    if (pStats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pStats = Xcp_Statistics;
    return E_OK;
}

Std_ReturnType Xcp_LockResources(uint8 ResourceMask)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Xcp_UnlockedMask = (uint8)(Xcp_UnlockedMask &
                               (uint8)(~ResourceMask));
    return E_OK;
}

Std_ReturnType Xcp_SetDiagLock(boolean Lock)
{
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    Xcp_DiagLock = Lock;
    return E_OK;
}

Std_ReturnType Xcp_GetDiagLock(boolean *pLock)
{
    if (pLock == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Xcp_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_XCP, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    *pLock = Xcp_DiagLock;
    return E_OK;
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
