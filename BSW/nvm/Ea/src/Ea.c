/**
 * @file    Ea.c
 * @brief   Ea 实现：块头、实例轮转、CRC 校验与同步 EEPROM 后端。
 */

#include "Ea.h"
#include "Eep.h"
#include "Det.h"

#include <string.h>

/** @brief 无作业。 */
#define EA_JOBTYPE_NONE         ((uint8)0U)
/** @brief 写块作业。 */
#define EA_JOBTYPE_WRITE        ((uint8)1U)
/** @brief 删除块作业。 */
#define EA_JOBTYPE_ERASE        ((uint8)2U)

/** @brief 作业状态：空闲。 */
#define EA_STATE_IDLE           ((uint8)0U)
/** @brief 作业状态：准备实例。 */
#define EA_STATE_PREPARE        ((uint8)1U)
/** @brief 作业状态：回读校验。 */
#define EA_STATE_VERIFY         ((uint8)2U)

/** @brief 区域头魔数 "EAP1"。 */
#define EA_AREA_MAGIC           ((uint32)0x45415031U)
/** @brief 区域有效标志。 */
#define EA_AREA_STATE_VALID     ((uint8)0xA5U)
/** @brief 数据区起始地址。 */
#define EA_SLOT_BASE            ((uint32)16U)

/** @brief 实例选择结果。 */
typedef struct Ea_SelectedType_tag {
    boolean Found;
    uint8   Instance;
    uint8   Length;
    uint16  Sequence;
} Ea_SelectedType;

/** @brief 当前作业描述。 */
typedef struct Ea_JobType_tag {
    uint8  Type;
    uint8  Block;
    uint8  Instance;
    uint16 Sequence;
    uint32 Address;
} Ea_JobType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/** @brief 驱动状态。 */
static uint8 Ea_Status;
/** @brief 最近作业结果。 */
static uint8 Ea_JobResult;
/** @brief 是否已初始化。 */
static boolean Ea_Initialized;
/** @brief EEPROM 区域格式次数。 */
static uint16 Ea_AreaSequence;
/** @brief 健康与轮转统计。 */
static Ea_StatisticsType Ea_Statistics;

/** @brief 当前作业。 */
static Ea_JobType Ea_Job;
/** @brief 作业状态。 */
static uint8 Ea_JobState;

/** @brief 实例槽打包缓冲区。 */
static uint8 Ea_SlotBuffer[EA_SLOT_SIZE];
/** @brief 待写数据。 */
static uint8 Ea_JobData[EA_CFG_BLOCK_DATA_LENGTH];
/** @brief 读作业临时数据。 */
static uint8 Ea_ReadBuffer[EA_CFG_BLOCK_DATA_LENGTH];
/** @brief 回读校验临时数据。 */
static uint8 Ea_VerifyData[EA_CFG_BLOCK_DATA_LENGTH];

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  小端写入 16 位整数。
 */
static void Ea_PutU16(uint8 *Dst, uint16 Value)
{
    Dst[0] = (uint8)(Value & 0xFFU);
    Dst[1] = (uint8)((Value >> 8) & 0xFFU);
}

/**
 * @brief  小端读取 16 位整数。
 */
static uint16 Ea_GetU16(const uint8 *Src)
{
    return (uint16)((uint16)Src[0] | ((uint16)Src[1] << 8));
}

/**
 * @brief  小端写入 32 位整数。
 */
static void Ea_PutU32(uint8 *Dst, uint32 Value)
{
    Dst[0] = (uint8)(Value & 0xFFU);
    Dst[1] = (uint8)((Value >> 8) & 0xFFU);
    Dst[2] = (uint8)((Value >> 16) & 0xFFU);
    Dst[3] = (uint8)((Value >> 24) & 0xFFU);
}

/**
 * @brief  小端读取 32 位整数。
 */
static uint32 Ea_GetU32(const uint8 *Src)
{
    return ((uint32)Src[0]) |
           ((uint32)Src[1] << 8) |
           ((uint32)Src[2] << 16) |
           ((uint32)Src[3] << 24);
}

/**
 * @brief  CRC8：多项式 0x2F，初值 0xFF，结果异或 0xFF。
 */
static uint8 Ea_Crc8(const uint8 *Data, uint32 Length)
{
    uint8 crc = 0xFFU;
    uint32 i;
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
 * @brief  计算实例槽地址。
 */
static uint32 Ea_SlotAddress(uint16 BlockNumber, uint8 Instance)
{
    return EA_SLOT_BASE +
           ((((uint32)BlockNumber * (uint32)EA_INSTANCE_COUNT) +
             (uint32)Instance) *
            (uint32)EA_SLOT_SIZE);
}

/**
 * @brief  判断序号 a 是否比 b 新（考虑回绕）。
 */
static boolean Ea_IsNewer(uint16 NewSequence, uint16 OldSequence)
{
    return ((sint16)(NewSequence - OldSequence) > 0) ? TRUE : FALSE;
}

/**
 * @brief  读取并校验一个实例槽。
 * @param  Address     槽地址。
 * @param  BlockNumber 期望块号。
 * @param  Instance    期望实例号。
 * @param  Data        数据输出（可为 NULL_PTR）。
 * @param  Length      输出长度。
 * @param  Sequence    输出序号。
 * @return TRUE 表示槽结构有效且 CRC 正确。
 */
static boolean Ea_LoadSlot(uint32 Address, uint16 BlockNumber, uint8 Instance,
                           uint8 *Data, uint8 *Length, uint16 *Sequence)
{
    uint8 length;
    uint16 sequence;

    if (Eep_Read(Address, Ea_SlotBuffer, (uint32)EA_SLOT_SIZE) != E_OK) {
        return FALSE;
    }
    if (Ea_GetU16(&Ea_SlotBuffer[0]) != BlockNumber) {
        return FALSE;
    }
    if ((uint8)Ea_SlotBuffer[6] != Instance) {
        return FALSE;
    }
    if (Ea_SlotBuffer[3] != Ea_Crc8(Ea_SlotBuffer, 3U)) {
        ++Ea_Statistics.CrcErrors;
        return FALSE;
    }

    length = (uint8)Ea_SlotBuffer[2];
    sequence = Ea_GetU16(&Ea_SlotBuffer[4]);
    if (length == 0U) {
        /* 删除标记实例。 */
        *Length = length;
        *Sequence = sequence;
        return TRUE;
    }
    if (length != (uint8)EA_CFG_BLOCK_DATA_LENGTH) {
        return FALSE;
    }
    if (Ea_SlotBuffer[7] !=
        Ea_Crc8(&Ea_SlotBuffer[EA_SLOT_HEADER_SIZE],
                (uint32)EA_CFG_BLOCK_DATA_LENGTH)) {
        ++Ea_Statistics.CrcErrors;
        return FALSE;
    }
    if (Data != NULL_PTR) {
        (void)memcpy(Data, &Ea_SlotBuffer[EA_SLOT_HEADER_SIZE],
                     (size_t)EA_CFG_BLOCK_DATA_LENGTH);
    }
    *Length = length;
    *Sequence = sequence;
    return TRUE;
}

/**
 * @brief  选择块的最新有效实例。
 */
static void Ea_SelectNewest(uint16 BlockNumber, Ea_SelectedType *Selected)
{
    uint8 instance;
    uint8 length;
    uint16 sequence;

    Selected->Found = FALSE;
    Selected->Instance = 0U;
    Selected->Length = 0U;
    Selected->Sequence = 0U;

    for (instance = 0U; instance < EA_INSTANCE_COUNT; ++instance) {
        if (Ea_LoadSlot(Ea_SlotAddress(BlockNumber, instance), BlockNumber,
                        instance, NULL_PTR, &length, &sequence) == FALSE) {
            continue;
        }
        if ((Selected->Found == FALSE) ||
            (Ea_IsNewer(sequence, Selected->Sequence) != FALSE)) {
            if (Selected->Found != FALSE) {
                ++Ea_Statistics.InstanceSwitches;
            }
            Selected->Found = TRUE;
            Selected->Instance = instance;
            Selected->Length = length;
            Selected->Sequence = sequence;
        }
    }
}

/**
 * @brief  写入 EEPROM 区域头。
 */
static Std_ReturnType Ea_WriteAreaHeader(uint16 Sequence)
{
    uint8 header[EA_AREA_HEADER_SIZE];

    (void)memset(header, 0xFF, (size_t)EA_AREA_HEADER_SIZE);
    Ea_PutU32(&header[0], EA_AREA_MAGIC);
    Ea_PutU16(&header[4], Sequence);
    header[6] = EA_AREA_STATE_VALID;
    header[7] = Ea_Crc8(header, 7U);

    return Eep_Write(0U, header, (uint32)EA_AREA_HEADER_SIZE);
}

/**
 * @brief  读取并校验 EEPROM 区域头。
 */
static boolean Ea_ReadAreaHeader(uint16 *Sequence)
{
    uint8 header[EA_AREA_HEADER_SIZE];

    if (Eep_Read(0U, header, (uint32)EA_AREA_HEADER_SIZE) != E_OK) {
        return FALSE;
    }
    if (Ea_GetU32(&header[0]) != EA_AREA_MAGIC) {
        return FALSE;
    }
    if (header[6] != EA_AREA_STATE_VALID) {
        return FALSE;
    }
    if (header[7] != Ea_Crc8(header, 7U)) {
        return FALSE;
    }
    *Sequence = Ea_GetU16(&header[4]);
    return TRUE;
}

/**
 * @brief  结束当前作业。
 */
static void Ea_FinishJob(uint8 Result)
{
    Ea_Status = MEMIF_IDLE;
    Ea_JobResult = Result;
    Ea_Job.Type = EA_JOBTYPE_NONE;
    Ea_Job.Block = 0U;
    Ea_Job.Instance = 0U;
    Ea_Job.Sequence = 0U;
    Ea_Job.Address = 0U;
    Ea_JobState = EA_STATE_IDLE;
}

/**
 * @brief  构造实例槽。
 */
static void Ea_BuildSlot(uint16 BlockNumber, uint8 Instance, uint16 Sequence,
                         uint8 Length, const uint8 *Data)
{
    (void)memset(Ea_SlotBuffer, 0xFF, (size_t)EA_SLOT_SIZE);
    Ea_PutU16(&Ea_SlotBuffer[0], BlockNumber);
    Ea_SlotBuffer[2] = Length;
    Ea_SlotBuffer[3] = Ea_Crc8(Ea_SlotBuffer, 3U);
    Ea_PutU16(&Ea_SlotBuffer[4], Sequence);
    Ea_SlotBuffer[6] = Instance;
    if (Length > 0U) {
        (void)memcpy(&Ea_SlotBuffer[EA_SLOT_HEADER_SIZE], Data,
                     (size_t)Length);
        Ea_SlotBuffer[7] = Ea_Crc8(&Ea_SlotBuffer[EA_SLOT_HEADER_SIZE],
                                    (uint32)Length);
    }
}

void Ea_Init(void)
{
    uint16 sequence = 0U;

    if (Eep_GetStatus() == EEP_UNINIT) {
        Eep_Init();
    }

    Ea_Status = MEMIF_IDLE;
    Ea_JobResult = MEMIF_JOB_OK;
    Ea_Job.Type = EA_JOBTYPE_NONE;
    Ea_Job.Block = 0U;
    Ea_Job.Instance = 0U;
    Ea_Job.Sequence = 0U;
    Ea_Job.Address = 0U;
    Ea_JobState = EA_STATE_IDLE;
    Ea_AreaSequence = 0U;
    (void)memset(&Ea_Statistics, 0, sizeof(Ea_Statistics));

    if (Ea_ReadAreaHeader(&sequence) == FALSE) {
        if (Eep_Erase(0U, EEP_TOTAL_SIZE) != E_OK) {
            Ea_Initialized = FALSE;
            return;
        }
        if (Ea_WriteAreaHeader(0U) != E_OK) {
            Ea_Initialized = FALSE;
            return;
        }
        Ea_AreaSequence = 0U;
        ++Ea_Statistics.AreaFormats;
    } else {
        Ea_AreaSequence = sequence;
    }

    Ea_Initialized = TRUE;
}

Std_ReturnType Ea_Read(uint16 BlockNumber, uint16 BlockOffset,
                       uint8 *DataBufferPtr, uint16 Length)
{
    Ea_SelectedType selected;
    uint8 length = 0U;
    uint16 sequence = 0U;

    if (Ea_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (BlockNumber >= BSW_CFG_EA_MAX_BLOCK) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (DataBufferPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Length == 0U) {
        return E_OK;
    }
    if ((BlockOffset >= EA_CFG_BLOCK_DATA_LENGTH) ||
        (Length > (EA_CFG_BLOCK_DATA_LENGTH - BlockOffset))) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_RECEIVE, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }

    Ea_SelectNewest(BlockNumber, &selected);
    if ((selected.Found == FALSE) || (selected.Length == 0U)) {
        return E_NOT_OK;
    }
    if (Ea_LoadSlot(Ea_SlotAddress(BlockNumber, selected.Instance),
                    BlockNumber, selected.Instance, Ea_ReadBuffer, &length,
                    &sequence) == FALSE) {
        return E_NOT_OK;
    }
    if ((length != (uint8)EA_CFG_BLOCK_DATA_LENGTH) ||
        (sequence != selected.Sequence)) {
        return E_NOT_OK;
    }

    (void)memcpy(DataBufferPtr, &Ea_ReadBuffer[BlockOffset], (size_t)Length);
    ++Ea_Statistics.ReadCount;
    return E_OK;
}

Std_ReturnType Ea_Write(uint16 BlockNumber, const uint8 *DataBufferPtr)
{
    if (Ea_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (BlockNumber >= BSW_CFG_EA_MAX_BLOCK) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (DataBufferPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Ea_Status == MEMIF_BUSY) {
        return E_NOT_OK;
    }

    (void)memcpy(Ea_JobData, DataBufferPtr,
                 (size_t)EA_CFG_BLOCK_DATA_LENGTH);
    Ea_Job.Type = EA_JOBTYPE_WRITE;
    Ea_Job.Block = (uint8)BlockNumber;
    Ea_Job.Instance = 0U;
    Ea_Job.Sequence = 0U;
    Ea_Job.Address = 0U;
    Ea_Status = MEMIF_BUSY;
    Ea_JobResult = MEMIF_JOB_PENDING;
    Ea_JobState = EA_STATE_PREPARE;
    return E_OK;
}

Std_ReturnType Ea_Erase(uint16 BlockNumber)
{
    if (Ea_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (BlockNumber >= BSW_CFG_EA_MAX_BLOCK) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (Ea_Status == MEMIF_BUSY) {
        return E_NOT_OK;
    }

    Ea_Job.Type = EA_JOBTYPE_ERASE;
    Ea_Job.Block = (uint8)BlockNumber;
    Ea_Job.Instance = 0U;
    Ea_Job.Sequence = 0U;
    Ea_Job.Address = 0U;
    Ea_Status = MEMIF_BUSY;
    Ea_JobResult = MEMIF_JOB_PENDING;
    Ea_JobState = EA_STATE_PREPARE;
    return E_OK;
}

uint8 Ea_GetStatus(void)
{
    if (Ea_Initialized == FALSE) {
        return MEMIF_UNINIT;
    }
    return Ea_Status;
}

uint8 Ea_GetJobResult(void)
{
    if (Ea_Initialized == FALSE) {
        return MEMIF_JOB_FAILED;
    }
    return Ea_JobResult;
}

void Ea_MainFunction(void)
{
    Ea_SelectedType selected;
    uint8 targetInstance;
    uint16 targetSequence;
    uint8 targetLength;
    uint8 verifyLength = 0U;
    uint16 verifySequence = 0U;

    if (Ea_Initialized == FALSE) {
        return;
    }

    switch (Ea_JobState) {
    case EA_STATE_PREPARE:
        if (Ea_Job.Type == EA_JOBTYPE_NONE) {
            Ea_JobState = EA_STATE_IDLE;
            break;
        }
        Ea_SelectNewest((uint16)Ea_Job.Block, &selected);
        targetInstance = (selected.Found != FALSE)
                             ? (uint8)((selected.Instance + 1U) %
                                       (uint8)EA_INSTANCE_COUNT)
                             : 0U;
        targetSequence = (selected.Found != FALSE)
                             ? (uint16)(selected.Sequence + 1U)
                             : 1U;
        targetLength = (Ea_Job.Type == EA_JOBTYPE_ERASE)
                           ? 0U
                           : (uint8)EA_CFG_BLOCK_DATA_LENGTH;

        Ea_BuildSlot((uint16)Ea_Job.Block, targetInstance, targetSequence,
                     targetLength, Ea_JobData);
        Ea_Job.Address = Ea_SlotAddress((uint16)Ea_Job.Block, targetInstance);
        Ea_Job.Instance = targetInstance;
        Ea_Job.Sequence = targetSequence;

        if (Eep_Write(Ea_Job.Address, Ea_SlotBuffer, (uint32)EA_SLOT_SIZE) !=
            E_OK) {
            ++Ea_Statistics.VerifyFailures;
            Ea_FinishJob(MEMIF_JOB_FAILED);
            break;
        }
        Ea_JobState = EA_STATE_VERIFY;
        break;

    case EA_STATE_VERIFY:
        if (Ea_LoadSlot(Ea_Job.Address, (uint16)Ea_Job.Block, Ea_Job.Instance,
                        Ea_VerifyData, &verifyLength, &verifySequence) ==
            FALSE) {
            ++Ea_Statistics.VerifyFailures;
            Ea_FinishJob(MEMIF_JOB_FAILED);
            break;
        }
        if (verifySequence != Ea_Job.Sequence) {
            ++Ea_Statistics.VerifyFailures;
            Ea_FinishJob(MEMIF_JOB_FAILED);
            break;
        }
        if (Ea_Job.Type == EA_JOBTYPE_ERASE) {
            if (verifyLength != 0U) {
                ++Ea_Statistics.VerifyFailures;
                Ea_FinishJob(MEMIF_JOB_FAILED);
                break;
            }
            ++Ea_Statistics.EraseCount;
        } else {
            if (verifyLength != (uint8)EA_CFG_BLOCK_DATA_LENGTH) {
                ++Ea_Statistics.VerifyFailures;
                Ea_FinishJob(MEMIF_JOB_FAILED);
                break;
            }
            if (memcmp(Ea_VerifyData, Ea_JobData,
                       (size_t)EA_CFG_BLOCK_DATA_LENGTH) != 0) {
                /* 回读数据内容确认写入一致。 */
                ++Ea_Statistics.VerifyFailures;
                Ea_FinishJob(MEMIF_JOB_FAILED);
                break;
            }
            ++Ea_Statistics.WriteCount;
        }
        Ea_FinishJob(MEMIF_JOB_OK);
        break;

    default:
        break;
    }
}

Std_ReturnType Ea_GetStatistics(Ea_StatisticsType *stats)
{
    if (Ea_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = Ea_Statistics;
    return E_OK;
}

void Ea_ResetStatistics(void)
{
    (void)memset(&Ea_Statistics, 0, sizeof(Ea_Statistics));
}

Std_ReturnType Ea_GetCapacity(Ea_CapacityType *capacity)
{
    if (capacity == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    capacity->MaxBlocks = (uint16)BSW_CFG_EA_MAX_BLOCK;
    capacity->BlockDataLength = EA_CFG_BLOCK_DATA_LENGTH;
    capacity->InstanceCount = EA_INSTANCE_COUNT;
    capacity->TotalSize = EEP_TOTAL_SIZE;
    return E_OK;
}

void Ea_GetVersionInfo(Std_VersionInfoType *VersionInfo)
{
    if (VersionInfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_EA, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    VersionInfo->vendorID = SMARTCAROS_VENDOR_ID;
    VersionInfo->moduleID = BSW_MODULE_ID_EA;
    VersionInfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    VersionInfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    VersionInfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
