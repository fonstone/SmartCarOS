/**
 * @file    NvM.c
 * @brief   NvM 实现：块描述符、优先级作业队列、CRC、冗余与读写状态机。
 */

#include "NvM.h"
#include "Det.h"

#include <string.h>

/** @brief 无作业。 */
#define NVM_JOB_NONE                ((uint8)0U)
/** @brief 读块作业。 */
#define NVM_JOB_READ                ((uint8)1U)
/** @brief 写块作业。 */
#define NVM_JOB_WRITE               ((uint8)2U)
/** @brief 擦除块作业。 */
#define NVM_JOB_ERASE               ((uint8)3U)

/** @brief 作业状态：空闲。 */
#define NVM_STATE_IDLE              ((uint8)0U)
/** @brief 作业状态：准备映像。 */
#define NVM_STATE_PREPARE           ((uint8)1U)
/** @brief 作业状态：下发 MemIf 请求。 */
#define NVM_STATE_MEM_REQUEST       ((uint8)2U)
/** @brief 作业状态：等待 MemIf 完成。 */
#define NVM_STATE_MEM_WAIT          ((uint8)3U)
/** @brief 作业状态：回读校验。 */
#define NVM_STATE_VERIFY            ((uint8)4U)
/** @brief 作业状态：下发冗余副本写请求。 */
#define NVM_STATE_REDUNDANCY_REQ    ((uint8)5U)
/** @brief 作业状态：等待冗余副本完成。 */
#define NVM_STATE_REDUNDANCY_WAIT   ((uint8)6U)
/** @brief 作业状态：冗余副本回读校验。 */
#define NVM_STATE_REDUNDANCY_VERIFY ((uint8)7U)

/** @brief 队列中的作业。 */
typedef struct NvM_JobEntryType_tag {
    uint16      BlockId;
    uint8       JobType;
    void       *DstPtr;
    const void *SrcPtr;
} NvM_JobEntryType;

/** @brief 当前执行作业。 */
typedef struct NvM_ActiveJobType_tag {
    uint8       State;
    uint8       Type;
    uint16      BlockIndex;
    uint16      BlockId;
    void       *DstPtr;
    const void *SrcPtr;
    uint16      Retry;
    boolean     RedundancyIssued;
} NvM_ActiveJobType;

/** @brief 块运行时状态。 */
typedef struct NvM_BlockRuntimeType_tag {
    uint8   Result;
    uint32  RamCrc;
    boolean RamBlockChanged;
    boolean WrittenOnce;
} NvM_BlockRuntimeType;

/** @brief ReadAll/WriteAll 批量请求。 */
typedef struct NvM_BulkType_tag {
    boolean Active;
    boolean WriteAll;
    uint16  Index;
} NvM_BulkType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/* NV 块默认 RAM 映像。 */
static uint8 NvM_RamBlock01[8];
static uint8 NvM_RamBlock02[4];
static uint8 NvM_RamBlock03[1];
static uint8 NvM_RamBlock04[8];
static uint8 NvM_RamBlock05[2];
static uint8 NvM_RamBlock06[8];
static uint8 NvM_RamBlock07[4];
static uint8 NvM_RamBlock08[8];
static uint8 NvM_DemEventRam[16][12];

static boolean NvM_Initialized;
static NvM_BlockRuntimeType NvM_BlockRuntime[BSW_CFG_NVM_MAX_BLOCK];

static NvM_JobEntryType NvM_StdQueue[BSW_CFG_NVM_JOB_QUEUE_SIZE];
static NvM_JobEntryType NvM_ImmQueue[BSW_CFG_NVM_JOB_QUEUE_SIZE];
static uint16 NvM_StdQueueCount;
static uint16 NvM_ImmQueueCount;

static NvM_ActiveJobType NvM_Active;
static NvM_BulkType NvM_Bulk;

static uint8 NvM_JobImage[NVM_CFG_IMAGE_LENGTH];
static uint8 NvM_VerifyImage[NVM_CFG_IMAGE_LENGTH];

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"

/* ROM 默认值。 */
static const uint8 NvM_RomBlock01[8] = { 0x01U, 0x02U, 0x03U, 0x04U,
                                         0x05U, 0x06U, 0x07U, 0x08U };
static const uint8 NvM_RomBlock02[4] = { 0xDEU, 0xADU, 0xBEU, 0xEFU };
static const uint8 NvM_RomBlock03[1] = { 0x5AU };
static const uint8 NvM_RomBlock05[2] = { 0x12U, 0x34U };
static const uint8 NvM_RomBlock08[8] = { 0x81U, 0x82U, 0x83U, 0x84U,
                                         0x85U, 0x86U, 0x87U, 0x88U };

/** @brief 默认 NV 块配置。 */
const NvM_BlockDescriptorType NvM_BlockConfig[] = {
    /* BlockId, Length, RAM, ROM, Device, CRC, Priority, WriteProt,
       WriteOnce, CalcRamCrc, ReadAll, WriteAll, RedundantDev,
       RedundantBlock, Callback */
    { 1U, 8U, (void *)NvM_RamBlock01, (const void *)NvM_RomBlock01,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 5U, FALSE, FALSE, TRUE, TRUE, TRUE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 2U, 4U, (void *)NvM_RamBlock02, (const void *)NvM_RomBlock02,
      MEMIF_DEVICE_FEE, NVM_CRC_32, 12U, FALSE, FALSE, FALSE, TRUE, TRUE,
      MEMIF_DEVICE_EA, 2U, NULL_PTR },
    { 3U, 1U, (void *)NvM_RamBlock03, (const void *)NvM_RomBlock03,
      MEMIF_DEVICE_FEE, NVM_CRC_8, 5U, FALSE, FALSE, FALSE, TRUE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 4U, 8U, (void *)NvM_RamBlock04, NULL_PTR,
      MEMIF_DEVICE_EA, NVM_CRC_16, 5U, FALSE, FALSE, FALSE, TRUE, TRUE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 5U, 2U, (void *)NvM_RamBlock05, (const void *)NvM_RomBlock05,
      MEMIF_DEVICE_EA, NVM_CRC_16, 5U, FALSE, FALSE, FALSE, FALSE, TRUE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 6U, 8U, (void *)NvM_RamBlock06, NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_NONE, 5U, FALSE, FALSE, FALSE, TRUE, TRUE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 7U, 4U, (void *)NvM_RamBlock07, NULL_PTR,
      MEMIF_DEVICE_EA, NVM_CRC_32, 5U, TRUE, FALSE, FALSE, TRUE, TRUE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 8U, 8U, (void *)NvM_RamBlock08, (const void *)NvM_RomBlock08,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 10U, FALSE, TRUE, FALSE, TRUE, TRUE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 9U, 12U, (void *)&NvM_DemEventRam[0][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 10U, 12U, (void *)&NvM_DemEventRam[1][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 11U, 12U, (void *)&NvM_DemEventRam[2][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 12U, 12U, (void *)&NvM_DemEventRam[3][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 13U, 12U, (void *)&NvM_DemEventRam[4][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 14U, 12U, (void *)&NvM_DemEventRam[5][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 15U, 12U, (void *)&NvM_DemEventRam[6][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 16U, 12U, (void *)&NvM_DemEventRam[7][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 17U, 12U, (void *)&NvM_DemEventRam[8][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 18U, 12U, (void *)&NvM_DemEventRam[9][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 19U, 12U, (void *)&NvM_DemEventRam[10][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 20U, 12U, (void *)&NvM_DemEventRam[11][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 21U, 12U, (void *)&NvM_DemEventRam[12][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 22U, 12U, (void *)&NvM_DemEventRam[13][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 23U, 12U, (void *)&NvM_DemEventRam[14][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR },
    { 24U, 12U, (void *)&NvM_DemEventRam[15][0], NULL_PTR,
      MEMIF_DEVICE_FEE, NVM_CRC_16, 4U, FALSE, FALSE, FALSE, FALSE, FALSE,
      NVM_REDUNDANCY_NONE, 0U, NULL_PTR }
};

/** @brief 默认块配置数量。 */
const uint16 NvM_BlockConfigCount =
    (uint16)(sizeof(NvM_BlockConfig) / sizeof(NvM_BlockConfig[0]));

#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  CRC8：多项式 0x2F，初值 0xFF，结果异或 0xFF。
 */
static uint8 NvM_Crc8(const uint8 *Data, uint16 Length)
{
    uint8 crc = 0xFFU;
    uint16 i;
    uint8 bit;

    for (i = 0U; i < Length; ++i) {
        crc = (uint8)(crc ^ Data[i]);
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x80U) != 0U) {
                crc = (uint8)((uint8)(crc << 1) ^ 0x2FU);
            } else {
                crc = (uint8)(crc << 1);
            }
        }
    }
    return (uint8)(crc ^ 0xFFU);
}

/**
 * @brief  CRC16：多项式 0x1021，初值 0xFFFF。
 */
static uint16 NvM_Crc16(const uint8 *Data, uint16 Length)
{
    uint16 crc = 0xFFFFU;
    uint16 i;
    uint8 bit;

    for (i = 0U; i < Length; ++i) {
        crc = (uint16)(crc ^ ((uint16)Data[i] << 8));
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x8000U) != 0U) {
                crc = (uint16)((uint16)(crc << 1) ^ 0x1021U);
            } else {
                crc = (uint16)(crc << 1);
            }
        }
    }
    return crc;
}

/**
 * @brief  CRC32：多项式 0x04C11DB7，初值 0xFFFFFFFF，结果异或 0xFFFFFFFF。
 */
static uint32 NvM_Crc32(const uint8 *Data, uint16 Length)
{
    uint32 crc = 0xFFFFFFFFU;
    uint16 i;
    uint8 bit;

    for (i = 0U; i < Length; ++i) {
        crc ^= ((uint32)Data[i] << 24);
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x80000000U) != 0U) {
                crc = (crc << 1) ^ 0x04C11DB7U;
            } else {
                crc = (crc << 1);
            }
        }
    }
    return (crc ^ 0xFFFFFFFFU);
}

/**
 * @brief  返回 CRC 类型对应的字节数。
 */
static uint8 NvM_CrcLength(uint8 CrcType)
{
    switch (CrcType) {
    case NVM_CRC_8:
        return 1U;
    case NVM_CRC_16:
        return 2U;
    case NVM_CRC_32:
        return 4U;
    default:
        return 0U;
    }
}

/**
 * @brief  按类型计算 CRC。
 */
static uint32 NvM_ComputeCrc(uint8 CrcType, const uint8 *Data, uint16 Length)
{
    switch (CrcType) {
    case NVM_CRC_8:
        return (uint32)NvM_Crc8(Data, Length);
    case NVM_CRC_16:
        return (uint32)NvM_Crc16(Data, Length);
    case NVM_CRC_32:
        return NvM_Crc32(Data, Length);
    default:
        return 0U;
    }
}

/**
 * @brief  把 CRC 以小端形式写入映像尾部。
 */
static void NvM_StoreCrc(uint8 CrcType, uint8 *Image, uint16 PayloadLength)
{
    uint32 crc = NvM_ComputeCrc(CrcType, Image, PayloadLength);
    uint8 crcLength = NvM_CrcLength(CrcType);
    uint8 i;

    for (i = 0U; i < crcLength; ++i) {
        Image[PayloadLength + i] = (uint8)((crc >> (8U * i)) & 0xFFU);
    }
}

/**
 * @brief  校验映像尾部 CRC。
 */
static boolean NvM_CheckCrc(uint8 CrcType, const uint8 *Image,
                            uint16 PayloadLength)
{
    uint8 crcLength = NvM_CrcLength(CrcType);
    uint32 stored = 0U;
    uint32 computed;
    uint8 i;

    if (crcLength == 0U) {
        return TRUE;
    }
    for (i = 0U; i < crcLength; ++i) {
        stored |= ((uint32)Image[PayloadLength + i]) << (8U * i);
    }
    computed = NvM_ComputeCrc(CrcType, Image, PayloadLength);
    return (stored == computed) ? TRUE : FALSE;
}

/**
 * @brief  按块号查找配置索引，找不到返回配置数量。
 */
static uint16 NvM_FindIndex(uint16 BlockId)
{
    uint16 i;

    for (i = 0U; i < NvM_BlockConfigCount; ++i) {
        if (NvM_BlockConfig[i].BlockId == BlockId) {
            return i;
        }
    }
    return NvM_BlockConfigCount;
}

/**
 * @brief  读取块优先级。
 */
static uint8 NvM_GetPriority(uint16 BlockId)
{
    uint16 index = NvM_FindIndex(BlockId);

    if (index >= NvM_BlockConfigCount) {
        return 0U;
    }
    return NvM_BlockConfig[index].BlockPriority;
}

/**
 * @brief  判断块是否已有挂起/执行中的作业。
 */
static boolean NvM_BlockIsPending(uint16 BlockId)
{
    uint16 i;

    if ((NvM_Active.State != NVM_STATE_IDLE) &&
        (NvM_Active.BlockId == BlockId)) {
        return TRUE;
    }
    for (i = 0U; i < NvM_StdQueueCount; ++i) {
        if (NvM_StdQueue[i].BlockId == BlockId) {
            return TRUE;
        }
    }
    for (i = 0U; i < NvM_ImmQueueCount; ++i) {
        if (NvM_ImmQueue[i].BlockId == BlockId) {
            return TRUE;
        }
    }
    return FALSE;
}

/**
 * @brief  按优先级插入队列（同优先级 FIFO）。
 */
static boolean NvM_PushQueue(NvM_JobEntryType *Queue, uint16 *Count,
                             const NvM_JobEntryType *Entry)
{
    uint8 priority = NvM_GetPriority(Entry->BlockId);
    uint16 position;
    uint16 i;

    if (*Count >= (uint16)BSW_CFG_NVM_JOB_QUEUE_SIZE) {
        return FALSE;
    }
    position = *Count;
    for (i = 0U; i < *Count; ++i) {
        if (priority > NvM_GetPriority(Queue[i].BlockId)) {
            position = i;
            break;
        }
    }
    for (i = *Count; i > position; --i) {
        Queue[i] = Queue[i - 1U];
    }
    Queue[position] = *Entry;
    *Count = (uint16)(*Count + 1U);
    return TRUE;
}

/**
 * @brief  把请求加入标准或立即队列。
 */
static Std_ReturnType NvM_Enqueue(uint16 BlockId, uint8 JobType, void *DstPtr,
                                  const void *SrcPtr)
{
    NvM_JobEntryType entry;
    boolean queued;

    entry.BlockId = BlockId;
    entry.JobType = JobType;
    entry.DstPtr = DstPtr;
    entry.SrcPtr = SrcPtr;

    if (NvM_GetPriority(BlockId) >= (uint8)NVM_CFG_IMMEDIATE_PRIORITY) {
        queued = NvM_PushQueue(NvM_ImmQueue, &NvM_ImmQueueCount, &entry);
    } else {
        queued = NvM_PushQueue(NvM_StdQueue, &NvM_StdQueueCount, &entry);
    }
    return (queued != FALSE) ? E_OK : E_NOT_OK;
}

/**
 * @brief  从队列取一个作业（立即队列优先）。
 */
static boolean NvM_PopQueue(NvM_JobEntryType *Entry)
{
    uint16 i;

    if (NvM_ImmQueueCount > 0U) {
        *Entry = NvM_ImmQueue[0];
        for (i = 1U; i < NvM_ImmQueueCount; ++i) {
            NvM_ImmQueue[i - 1U] = NvM_ImmQueue[i];
        }
        NvM_ImmQueueCount = (uint16)(NvM_ImmQueueCount - 1U);
        return TRUE;
    }
    if (NvM_StdQueueCount > 0U) {
        *Entry = NvM_StdQueue[0];
        for (i = 1U; i < NvM_StdQueueCount; ++i) {
            NvM_StdQueue[i - 1U] = NvM_StdQueue[i];
        }
        NvM_StdQueueCount = (uint16)(NvM_StdQueueCount - 1U);
        return TRUE;
    }
    return FALSE;
}

/**
 * @brief  结束当前作业并触发回调。
 */
static void NvM_FinishJob(uint8 Result)
{
    const NvM_BlockDescriptorType *desc =
        &NvM_BlockConfig[NvM_Active.BlockIndex];

    NvM_BlockRuntime[NvM_Active.BlockIndex].Result = Result;
    if (desc->SingleBlockCallback != NULL_PTR) {
        desc->SingleBlockCallback(desc->BlockId, Result);
    }
    NvM_Active.State = NVM_STATE_IDLE;
    NvM_Active.Type = NVM_JOB_NONE;
    NvM_Active.Retry = 0U;
    NvM_Active.RedundancyIssued = FALSE;
    NvM_Active.DstPtr = NULL_PTR;
    NvM_Active.SrcPtr = NULL_PTR;
}

/**
 * @brief  开始执行队列中的作业。
 */
static void NvM_StartJob(const NvM_JobEntryType *Entry)
{
    NvM_Active.State = NVM_STATE_PREPARE;
    NvM_Active.Type = Entry->JobType;
    NvM_Active.BlockId = Entry->BlockId;
    NvM_Active.BlockIndex = NvM_FindIndex(Entry->BlockId);
    NvM_Active.DstPtr = Entry->DstPtr;
    NvM_Active.SrcPtr = Entry->SrcPtr;
    NvM_Active.Retry = 0U;
    NvM_Active.RedundancyIssued = FALSE;
    NvM_BlockRuntime[NvM_Active.BlockIndex].Result = NVM_REQ_PENDING;
}

/**
 * @brief  组写映像：数据 + CRC + 0xFF 填充。
 */
static void NvM_PrepareWriteImage(const NvM_BlockDescriptorType *Desc)
{
    const void *source = (NvM_Active.SrcPtr != NULL_PTR)
                             ? NvM_Active.SrcPtr
                             : Desc->NvBlockBaseAddress;

    (void)memset(NvM_JobImage, 0xFF, (size_t)NVM_CFG_IMAGE_LENGTH);
    (void)memcpy(NvM_JobImage, source, (size_t)Desc->NvBlockLength);
    NvM_StoreCrc(Desc->CrcType, NvM_JobImage, Desc->NvBlockLength);
}

/**
 * @brief  读失败处理：ReadAll 场景下尽量使用 ROM 默认值。
 */
static void NvM_HandleReadFailure(const NvM_BlockDescriptorType *Desc,
                                  uint8 FailureResult)
{
    void *destination;
    uint16 index = NvM_Active.BlockIndex;

    if ((NvM_Bulk.Active != FALSE) && (NvM_Bulk.WriteAll == FALSE) &&
        (Desc->RomBlockAddress != NULL_PTR)) {
        destination = (NvM_Active.DstPtr != NULL_PTR)
                          ? NvM_Active.DstPtr
                          : Desc->NvBlockBaseAddress;
        (void)memcpy(destination, Desc->RomBlockAddress,
                     (size_t)Desc->NvBlockLength);
        NvM_BlockRuntime[index].RamBlockChanged = FALSE;
        NvM_FinishJob(NVM_REQ_RESTORED_FROM_ROM);
        return;
    }
    NvM_FinishJob(FailureResult);
}

/**
 * @brief  读作业的 CRC 校验与数据拷贝。
 */
static void NvM_VerifyRead(const NvM_BlockDescriptorType *Desc)
{
    void *destination;
    uint16 index = NvM_Active.BlockIndex;

    if (NvM_CheckCrc(Desc->CrcType, NvM_JobImage, Desc->NvBlockLength) ==
        FALSE) {
        NvM_HandleReadFailure(Desc, NVM_REQ_INTEGRITY_FAILED);
        return;
    }

    destination = (NvM_Active.DstPtr != NULL_PTR)
                      ? NvM_Active.DstPtr
                      : Desc->NvBlockBaseAddress;
    (void)memcpy(destination, NvM_JobImage, (size_t)Desc->NvBlockLength);
    if (Desc->CalcRamBlockCrc != FALSE) {
        NvM_BlockRuntime[index].RamCrc =
            NvM_ComputeCrc(Desc->CrcType, NvM_JobImage,
                           Desc->NvBlockLength);
    }
    NvM_BlockRuntime[index].RamBlockChanged = FALSE;
    NvM_FinishJob(NVM_REQ_OK);
}

/**
 * @brief  写作业的回读校验与冗余副本调度。
 */
static void NvM_VerifyWrite(const NvM_BlockDescriptorType *Desc)
{
    uint16 index = NvM_Active.BlockIndex;
    Std_ReturnType ret;

    ret = MemIf_Read(Desc->DeviceId, Desc->BlockId, 0U, NvM_VerifyImage,
                     (uint16)NVM_CFG_IMAGE_LENGTH);
    if (ret != E_OK) {
        NvM_FinishJob(NVM_REQ_NOT_OK);
        return;
    }
    if (memcmp(NvM_JobImage, NvM_VerifyImage,
               (size_t)NVM_CFG_IMAGE_LENGTH) != 0) {
        NvM_FinishJob(NVM_REQ_NOT_OK);
        return;
    }

    if ((Desc->RedundantDeviceId != NVM_REDUNDANCY_NONE) &&
        (NvM_Active.RedundancyIssued == FALSE)) {
        NvM_Active.State = NVM_STATE_REDUNDANCY_REQ;
        return;
    }

    if (Desc->CalcRamBlockCrc != FALSE) {
        NvM_BlockRuntime[index].RamCrc =
            NvM_ComputeCrc(Desc->CrcType, NvM_JobImage,
                           Desc->NvBlockLength);
    }
    NvM_BlockRuntime[index].WrittenOnce = TRUE;
    NvM_BlockRuntime[index].RamBlockChanged = FALSE;
    NvM_FinishJob(NVM_REQ_OK);
}

/**
 * @brief  执行一次状态机步骤。
 */
static void NvM_JobStep(void)
{
    const NvM_BlockDescriptorType *desc =
        &NvM_BlockConfig[NvM_Active.BlockIndex];
    Std_ReturnType ret;

    switch (NvM_Active.State) {
    case NVM_STATE_PREPARE:
        if (NvM_Active.Type == NVM_JOB_WRITE) {
            NvM_PrepareWriteImage(desc);
            NvM_Active.State = NVM_STATE_MEM_REQUEST;
        } else if ((NvM_Active.Type == NVM_JOB_READ) ||
                   (NvM_Active.Type == NVM_JOB_ERASE)) {
            NvM_Active.State = NVM_STATE_MEM_REQUEST;
        } else {
            NvM_FinishJob(NVM_REQ_NOT_OK);
        }
        break;

    case NVM_STATE_MEM_REQUEST:
        if (NvM_Active.Type == NVM_JOB_READ) {
            ret = MemIf_Read(desc->DeviceId, desc->BlockId, 0U, NvM_JobImage,
                             (uint16)NVM_CFG_IMAGE_LENGTH);
            if (ret == E_OK) {
                NvM_Active.State = NVM_STATE_VERIFY;
            } else if (MemIf_GetStatus(desc->DeviceId) == MEMIF_BUSY) {
                NvM_Active.Retry = (uint16)(NvM_Active.Retry + 1U);
                if (NvM_Active.Retry > (uint16)NVM_CFG_RETRY_LIMIT) {
                    NvM_FinishJob(NVM_REQ_NOT_OK);
                }
            } else {
                NvM_HandleReadFailure(desc, NVM_REQ_NOT_OK);
            }
        } else if (NvM_Active.Type == NVM_JOB_WRITE) {
            ret = MemIf_Write(desc->DeviceId, desc->BlockId, NvM_JobImage);
            if (ret == E_OK) {
                NvM_Active.State = NVM_STATE_MEM_WAIT;
            } else if (MemIf_GetStatus(desc->DeviceId) == MEMIF_BUSY) {
                NvM_Active.Retry = (uint16)(NvM_Active.Retry + 1U);
                if (NvM_Active.Retry > (uint16)NVM_CFG_RETRY_LIMIT) {
                    NvM_FinishJob(NVM_REQ_NOT_OK);
                }
            } else {
                NvM_FinishJob(NVM_REQ_NOT_OK);
            }
        } else {
            ret = MemIf_Erase(desc->DeviceId, desc->BlockId);
            if (ret == E_OK) {
                NvM_Active.State = NVM_STATE_MEM_WAIT;
            } else if (MemIf_GetStatus(desc->DeviceId) == MEMIF_BUSY) {
                NvM_Active.Retry = (uint16)(NvM_Active.Retry + 1U);
                if (NvM_Active.Retry > (uint16)NVM_CFG_RETRY_LIMIT) {
                    NvM_FinishJob(NVM_REQ_NOT_OK);
                }
            } else {
                NvM_FinishJob(NVM_REQ_NOT_OK);
            }
        }
        break;

    case NVM_STATE_MEM_WAIT:
        if (MemIf_GetStatus(desc->DeviceId) == MEMIF_BUSY) {
            break;
        }
        if (MemIf_GetJobResult(desc->DeviceId) != MEMIF_JOB_OK) {
            NvM_FinishJob(NVM_REQ_NOT_OK);
            break;
        }
        NvM_Active.State = NVM_STATE_VERIFY;
        break;

    case NVM_STATE_VERIFY:
        if (NvM_Active.Type == NVM_JOB_READ) {
            NvM_VerifyRead(desc);
        } else if (NvM_Active.Type == NVM_JOB_WRITE) {
            NvM_VerifyWrite(desc);
        } else {
            NvM_BlockRuntime[NvM_Active.BlockIndex].WrittenOnce = FALSE;
            NvM_BlockRuntime[NvM_Active.BlockIndex].RamBlockChanged = FALSE;
            NvM_FinishJob(NVM_REQ_OK);
        }
        break;

    case NVM_STATE_REDUNDANCY_REQ:
        ret = MemIf_Write(desc->RedundantDeviceId, desc->RedundantBlockId,
                          NvM_JobImage);
        if (ret == E_OK) {
            NvM_Active.RedundancyIssued = TRUE;
            NvM_Active.State = NVM_STATE_REDUNDANCY_WAIT;
        } else if (MemIf_GetStatus(desc->RedundantDeviceId) == MEMIF_BUSY) {
            NvM_Active.Retry = (uint16)(NvM_Active.Retry + 1U);
            if (NvM_Active.Retry > (uint16)NVM_CFG_RETRY_LIMIT) {
                NvM_FinishJob(NVM_REQ_NOT_OK);
            }
        } else {
            NvM_FinishJob(NVM_REQ_NOT_OK);
        }
        break;

    case NVM_STATE_REDUNDANCY_WAIT:
        if (MemIf_GetStatus(desc->RedundantDeviceId) == MEMIF_BUSY) {
            break;
        }
        if (MemIf_GetJobResult(desc->RedundantDeviceId) != MEMIF_JOB_OK) {
            NvM_FinishJob(NVM_REQ_NOT_OK);
            break;
        }
        NvM_Active.State = NVM_STATE_REDUNDANCY_VERIFY;
        break;

    case NVM_STATE_REDUNDANCY_VERIFY:
        ret = MemIf_Read(desc->RedundantDeviceId, desc->RedundantBlockId, 0U,
                         NvM_VerifyImage, (uint16)NVM_CFG_IMAGE_LENGTH);
        if (ret != E_OK) {
            NvM_FinishJob(NVM_REQ_NOT_OK);
            break;
        }
        if (memcmp(NvM_JobImage, NvM_VerifyImage,
                   (size_t)NVM_CFG_IMAGE_LENGTH) != 0) {
            NvM_FinishJob(NVM_REQ_NOT_OK);
            break;
        }
        if (desc->CalcRamBlockCrc != FALSE) {
            NvM_BlockRuntime[NvM_Active.BlockIndex].RamCrc =
                NvM_ComputeCrc(desc->CrcType, NvM_JobImage,
                               desc->NvBlockLength);
        }
        NvM_BlockRuntime[NvM_Active.BlockIndex].WrittenOnce = TRUE;
        NvM_BlockRuntime[NvM_Active.BlockIndex].RamBlockChanged = FALSE;
        NvM_FinishJob(NVM_REQ_OK);
        break;

    default:
        NvM_FinishJob(NVM_REQ_NOT_OK);
        break;
    }
}

/**
 * @brief  ReadAll/WriteAll 调度：队列空时投递下一个块。
 */
static void NvM_BulkSchedule(void)
{
    const NvM_BlockDescriptorType *desc;
    uint16 index;
    boolean selected;
    NvM_JobEntryType entry;

    if (NvM_Bulk.Active == FALSE) {
        return;
    }

    while (NvM_Bulk.Index < NvM_BlockConfigCount) {
        index = NvM_Bulk.Index;
        NvM_Bulk.Index = (uint16)(NvM_Bulk.Index + 1U);
        desc = &NvM_BlockConfig[index];

        selected = (NvM_Bulk.WriteAll != FALSE)
                       ? desc->SelectBlockForWriteAll
                       : desc->SelectBlockForReadAll;
        if (selected == FALSE) {
            continue;
        }

        if (NvM_Bulk.WriteAll != FALSE) {
            if (desc->WriteProt != FALSE) {
                NvM_BlockRuntime[index].Result = NVM_REQ_BLOCK_SKIPPED;
                continue;
            }
            if ((desc->WriteBlockOnce != FALSE) &&
                (NvM_BlockRuntime[index].WrittenOnce != FALSE)) {
                NvM_BlockRuntime[index].Result = NVM_REQ_BLOCK_SKIPPED;
                continue;
            }
            entry.JobType = NVM_JOB_WRITE;
        } else {
            entry.JobType = NVM_JOB_READ;
        }
        entry.BlockId = desc->BlockId;
        entry.DstPtr = NULL_PTR;
        entry.SrcPtr = NULL_PTR;
        if (NvM_PushQueue(NvM_StdQueue, &NvM_StdQueueCount, &entry) == FALSE) {
            /* 队列满时保持当前索引，下个周期重试。 */
            NvM_Bulk.Index = index;
            return;
        }
        NvM_BlockRuntime[index].Result = NVM_REQ_PENDING;
        return;
    }

    NvM_Bulk.Active = FALSE;
}

void NvM_Init(void)
{
    uint16 i;

    NvM_Initialized = FALSE;
    NvM_StdQueueCount = 0U;
    NvM_ImmQueueCount = 0U;
    NvM_Active.State = NVM_STATE_IDLE;
    NvM_Active.Type = NVM_JOB_NONE;
    NvM_Active.BlockIndex = 0U;
    NvM_Active.BlockId = 0U;
    NvM_Active.DstPtr = NULL_PTR;
    NvM_Active.SrcPtr = NULL_PTR;
    NvM_Active.Retry = 0U;
    NvM_Active.RedundancyIssued = FALSE;
    NvM_Bulk.Active = FALSE;
    NvM_Bulk.WriteAll = FALSE;
    NvM_Bulk.Index = 0U;

    for (i = 0U; i < BSW_CFG_NVM_MAX_BLOCK; ++i) {
        NvM_BlockRuntime[i].Result = NVM_REQ_NOT_OK;
        NvM_BlockRuntime[i].RamCrc = 0U;
        NvM_BlockRuntime[i].RamBlockChanged = FALSE;
        NvM_BlockRuntime[i].WrittenOnce = FALSE;
    }

    (void)memset(NvM_JobImage, 0xFF, (size_t)NVM_CFG_IMAGE_LENGTH);
    (void)memset(NvM_VerifyImage, 0xFF, (size_t)NVM_CFG_IMAGE_LENGTH);

    MemIf_Init();
    NvM_Initialized = TRUE;
}

void NvM_MainFunction(void)
{
    NvM_JobEntryType entry;

    if (NvM_Initialized == FALSE) {
        return;
    }

    MemIf_MainFunction();

    if (NvM_Active.State != NVM_STATE_IDLE) {
        NvM_JobStep();
        return;
    }

    if (NvM_PopQueue(&entry) != FALSE) {
        NvM_StartJob(&entry);
        return;
    }

    NvM_BulkSchedule();
}

Std_ReturnType NvM_ReadAll(void)
{
    if (NvM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((NvM_Bulk.Active != FALSE) || (NvM_Active.State != NVM_STATE_IDLE) ||
        (NvM_StdQueueCount > 0U) || (NvM_ImmQueueCount > 0U)) {
        return E_NOT_OK;
    }

    NvM_Bulk.Active = TRUE;
    NvM_Bulk.WriteAll = FALSE;
    NvM_Bulk.Index = 0U;
    return E_OK;
}

Std_ReturnType NvM_WriteAll(void)
{
    if (NvM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if ((NvM_Bulk.Active != FALSE) || (NvM_Active.State != NVM_STATE_IDLE) ||
        (NvM_StdQueueCount > 0U) || (NvM_ImmQueueCount > 0U)) {
        return E_NOT_OK;
    }

    NvM_Bulk.Active = TRUE;
    NvM_Bulk.WriteAll = TRUE;
    NvM_Bulk.Index = 0U;
    return E_OK;
}

Std_ReturnType NvM_ReadBlock(uint16 BlockId, void *NvM_DstPtr)
{
    uint16 index;

    if (NvM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    index = NvM_FindIndex(BlockId);
    if (index >= NvM_BlockConfigCount) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (NvM_BlockIsPending(BlockId) != FALSE) {
        return E_NOT_OK;
    }
    if (NvM_Enqueue(BlockId, NVM_JOB_READ, NvM_DstPtr, NULL_PTR) != E_OK) {
        return E_NOT_OK;
    }
    NvM_BlockRuntime[index].Result = NVM_REQ_PENDING;
    return E_OK;
}

Std_ReturnType NvM_WriteBlock(uint16 BlockId, const void *NvM_SrcPtr)
{
    uint16 index;

    if (NvM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    index = NvM_FindIndex(BlockId);
    if (index >= NvM_BlockConfigCount) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (NvM_BlockConfig[index].WriteProt != FALSE) {
        NvM_BlockRuntime[index].Result = NVM_REQ_NOT_OK;
        return E_NOT_OK;
    }
    if ((NvM_BlockConfig[index].WriteBlockOnce != FALSE) &&
        (NvM_BlockRuntime[index].WrittenOnce != FALSE)) {
        NvM_BlockRuntime[index].Result = NVM_REQ_BLOCK_SKIPPED;
        return E_NOT_OK;
    }
    if (NvM_BlockIsPending(BlockId) != FALSE) {
        return E_NOT_OK;
    }
    if (NvM_Enqueue(BlockId, NVM_JOB_WRITE, NULL_PTR, NvM_SrcPtr) != E_OK) {
        return E_NOT_OK;
    }
    NvM_BlockRuntime[index].Result = NVM_REQ_PENDING;
    return E_OK;
}

Std_ReturnType NvM_RestoreBlockDefaults(uint16 BlockId, void *NvM_DstPtr)
{
    uint16 index;
    void *destination;

    if (NvM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    index = NvM_FindIndex(BlockId);
    if (index >= NvM_BlockConfigCount) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (NvM_BlockConfig[index].RomBlockAddress == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_SET_MODE, BSW_E_PARAM_CONFIG);
        return E_NOT_OK;
    }
    if (NvM_BlockIsPending(BlockId) != FALSE) {
        return E_NOT_OK;
    }

    destination = (NvM_DstPtr != NULL_PTR)
                      ? NvM_DstPtr
                      : NvM_BlockConfig[index].NvBlockBaseAddress;
    (void)memcpy(destination, NvM_BlockConfig[index].RomBlockAddress,
                 (size_t)NvM_BlockConfig[index].NvBlockLength);
    if (NvM_BlockConfig[index].CalcRamBlockCrc != FALSE) {
        NvM_BlockRuntime[index].RamCrc =
            NvM_ComputeCrc(NvM_BlockConfig[index].CrcType,
                           NvM_BlockConfig[index].RomBlockAddress,
                           NvM_BlockConfig[index].NvBlockLength);
    }
    NvM_BlockRuntime[index].RamBlockChanged = TRUE;
    NvM_BlockRuntime[index].Result = NVM_REQ_RESTORED_FROM_ROM;
    return E_OK;
}

Std_ReturnType NvM_EraseNvBlock(uint16 BlockId)
{
    uint16 index;

    if (NvM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    index = NvM_FindIndex(BlockId);
    if (index >= NvM_BlockConfigCount) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (NvM_BlockConfig[index].WriteProt != FALSE) {
        NvM_BlockRuntime[index].Result = NVM_REQ_NOT_OK;
        return E_NOT_OK;
    }
    if (NvM_BlockIsPending(BlockId) != FALSE) {
        return E_NOT_OK;
    }
    if (NvM_Enqueue(BlockId, NVM_JOB_ERASE, NULL_PTR, NULL_PTR) != E_OK) {
        return E_NOT_OK;
    }
    NvM_BlockRuntime[index].Result = NVM_REQ_PENDING;
    return E_OK;
}

Std_ReturnType NvM_GetErrorStatus(uint16 BlockId, uint8 *RequestResultPtr)
{
    uint16 index;

    if (NvM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_GET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (RequestResultPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    index = NvM_FindIndex(BlockId);
    if (index >= NvM_BlockConfigCount) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_GET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    *RequestResultPtr = NvM_BlockRuntime[index].Result;
    return E_OK;
}

Std_ReturnType NvM_SetRamBlockStatus(uint16 BlockId, boolean BlockChanged)
{
    uint16 index;

    if (NvM_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    index = NvM_FindIndex(BlockId);
    if (index >= NvM_BlockConfigCount) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }

    NvM_BlockRuntime[index].RamBlockChanged = BlockChanged;
    return E_OK;
}

void NvM_GetVersionInfo(Std_VersionInfoType *VersionInfo)
{
    if (VersionInfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_NVM, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    VersionInfo->vendorID = SMARTCAROS_VENDOR_ID;
    VersionInfo->moduleID = BSW_MODULE_ID_NVM;
    VersionInfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    VersionInfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    VersionInfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
