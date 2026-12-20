/**
 * @file    Fee.c
 * @brief   Fee 实现：双 bank 日志式存储、磨损均衡、垃圾回收与 RAM 影子。
 */

#include "Fee.h"
#include "Fls.h"
#include "Det.h"

#include <string.h>

/** @brief 无作业。 */
#define FEE_JOBTYPE_NONE        ((uint8)0U)
/** @brief 写块作业。 */
#define FEE_JOBTYPE_WRITE       ((uint8)1U)
/** @brief 删除块作业。 */
#define FEE_JOBTYPE_ERASE       ((uint8)2U)

/** @brief 作业状态：空闲。 */
#define FEE_STATE_IDLE          ((uint8)0U)
/** @brief 作业状态：准备记录。 */
#define FEE_STATE_PREPARE       ((uint8)1U)
/** @brief 作业状态：等待 Flash 完成。 */
#define FEE_STATE_WAIT          ((uint8)2U)

/** @brief bank 头长度（字节）。 */
#define FEE_BANK_HDR_SIZE       ((uint32)16U)
/** @brief bank 头魔数 "FEEB"。 */
#define FEE_BANK_MAGIC          ((uint32)0x46454542U)
/** @brief bank 有效标志。 */
#define FEE_BANK_STATE_VALID    ((uint8)0xA5U)
/** @brief bank A 在 Flash 中的地址。 */
#define FEE_BANK_A_ADDRESS      ((uint32)0x00000000U)
/** @brief bank B 在 Flash 中的地址（第二个 bank）。 */
#define FEE_BANK_B_ADDRESS      ((uint32)FEE_BANK_SIZE)
/** @brief Fls 同步等待的最大轮询次数。 */
#define FEE_FLS_GUARD_LIMIT     ((uint32)1000U)

/** @brief 当前作业描述。 */
typedef struct Fee_JobType_tag {
    uint8  Type;
    uint8  Block;
    uint16 Length;
} Fee_JobType;

#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

/** @brief 驱动状态。 */
static uint8 Fee_Status;
/** @brief 最近作业结果。 */
static uint8 Fee_JobResult;
/** @brief 是否已初始化。 */
static boolean Fee_Initialized;
/** @brief 记录扫描是否待执行（FastInit）。 */
static boolean Fee_ScanPending;
/** @brief 当前写 bank。 */
static uint8 Fee_ActiveBank;
/** @brief 两个 bank 的序号。 */
static uint32 Fee_BankSequence[FEE_BANK_COUNT];
/** @brief 当前 bank 内写指针。 */
static uint32 Fee_WriteOffset;
/** @brief 垃圾回收次数。 */
static uint32 Fee_GCCount;
/** @brief 健康与磨损统计。 */
static Fee_StatisticsType Fee_Statistics;

/** @brief 块影子有效标志。 */
static boolean Fee_ShadowValid[BSW_CFG_FEE_MAX_BLOCK];
/** @brief 块影子数据。 */
static uint8 Fee_ShadowData[BSW_CFG_FEE_MAX_BLOCK][FEE_CFG_BLOCK_DATA_LENGTH];

/** @brief 当前作业。 */
static Fee_JobType Fee_Job;
/** @brief 作业状态。 */
static uint8 Fee_JobState;
/** @brief 当前记录长度。 */
static uint16 Fee_JobImageLength;
/** @brief 写失败后是否已尝试迁移。 */
static uint8 Fee_JobRetry;

/** @brief 记录打包缓冲区。 */
static uint8 Fee_RecordBuffer[FEE_MAX_RECORD_SIZE];
/** @brief 扫描缓冲区。 */
static uint8 Fee_ScanBuffer[FEE_MAX_RECORD_SIZE];
/** @brief 待写数据。 */
static uint8 Fee_JobData[FEE_CFG_BLOCK_DATA_LENGTH];

#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

/**
 * @brief  读取 bank 对应的 Flash 地址。
 */
static uint32 Fee_BankAddress(uint8 Bank)
{
    return (Bank == (uint8)0U) ? FEE_BANK_A_ADDRESS : FEE_BANK_B_ADDRESS;
}

/**
 * @brief  小端写入 16 位整数。
 */
static void Fee_PutU16(uint8 *Dst, uint16 Value)
{
    Dst[0] = (uint8)(Value & 0xFFU);
    Dst[1] = (uint8)((Value >> 8) & 0xFFU);
}

/**
 * @brief  小端读取 16 位整数。
 */
static uint16 Fee_GetU16(const uint8 *Src)
{
    return (uint16)((uint16)Src[0] | ((uint16)Src[1] << 8));
}

/**
 * @brief  小端写入 32 位整数。
 */
static void Fee_PutU32(uint8 *Dst, uint32 Value)
{
    Dst[0] = (uint8)(Value & 0xFFU);
    Dst[1] = (uint8)((Value >> 8) & 0xFFU);
    Dst[2] = (uint8)((Value >> 16) & 0xFFU);
    Dst[3] = (uint8)((Value >> 24) & 0xFFU);
}

/**
 * @brief  小端读取 32 位整数。
 */
static uint32 Fee_GetU32(const uint8 *Src)
{
    return ((uint32)Src[0]) |
           ((uint32)Src[1] << 8) |
           ((uint32)Src[2] << 16) |
           ((uint32)Src[3] << 24);
}

/**
 * @brief  CRC8：多项式 0x2F，初值 0xFF，结果异或 0xFF。
 */
static uint8 Fee_Crc8(const uint8 *Data, uint32 Length)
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
 * @brief  CRC32：多项式 0x04C11DB7，初值 0xFFFFFFFF，结果异或 0xFFFFFFFF。
 */
static uint32 Fee_Crc32(const uint8 *Data, uint32 Length)
{
    uint32 crc = 0xFFFFFFFFU;
    uint32 i;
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
 * @brief  同步执行一次 Fls 读作业。
 */
static Std_ReturnType Fee_FlsRead(uint32 Address, uint8 *Data, uint32 Length)
{
    uint32 guard = 0U;

    if (Fls_Read(Address, Data, Length) != E_OK) {
        return E_NOT_OK;
    }
    while (Fls_GetStatus() == FLS_BUSY) {
        Fls_MainFunction();
        ++guard;
        if (guard > FEE_FLS_GUARD_LIMIT) {
            return E_NOT_OK;
        }
    }
    return (Fls_GetJobResult() == FLS_JOB_OK) ? E_OK : E_NOT_OK;
}
/**
 * @brief  同步执行一次 Fls 写作业。
 */
static Std_ReturnType Fee_FlsWrite(uint32 Address, const uint8 *Data,
                                   uint32 Length)
{
    uint32 guard = 0U;

    if (Fls_GetStatus() != FLS_IDLE) {
        return E_NOT_OK;
    }
    if (Fls_Write(Address, Data, Length) != E_OK) {
        return E_NOT_OK;
    }
    while (Fls_GetStatus() == FLS_BUSY) {
        Fls_MainFunction();
        ++guard;
        if (guard > FEE_FLS_GUARD_LIMIT) {
            return E_NOT_OK;
        }
    }
    return (Fls_GetJobResult() == FLS_JOB_OK) ? E_OK : E_NOT_OK;
}

/**
 * @brief  同步执行一次 Fls 擦除作业。
 */
static Std_ReturnType Fee_FlsErase(uint32 Address, uint32 Length)
{
    uint32 guard = 0U;

    if (Fls_Erase(Address, Length) != E_OK) {
        return E_NOT_OK;
    }
    while (Fls_GetStatus() == FLS_BUSY) {
        Fls_MainFunction();
        ++guard;
        if (guard > FEE_FLS_GUARD_LIMIT) {
            return E_NOT_OK;
        }
    }
    if (Fls_GetJobResult() == FLS_JOB_OK) {
        uint8 bank = (Address < FEE_BANK_SIZE) ? 0U : 1U;
        if (bank < FEE_BANK_COUNT) {
            ++Fee_Statistics.BankEraseCount[bank];
        }
        return E_OK;
    }
    return E_NOT_OK;
}

/**
 * @brief  在记录缓冲区中构造 bank 头。
 */
static void Fee_BuildBankHeader(uint32 Sequence)
{
    (void)memset(Fee_RecordBuffer, 0xFF, (size_t)FEE_BANK_HDR_SIZE);
    Fee_PutU32(&Fee_RecordBuffer[0], FEE_BANK_MAGIC);
    Fee_PutU32(&Fee_RecordBuffer[4], Sequence);
    Fee_RecordBuffer[8] = FEE_BANK_STATE_VALID;
    Fee_RecordBuffer[9] = Fee_Crc8(Fee_RecordBuffer, 9U);
}

/**
 * @brief  读取并校验 bank 头。
 */
static boolean Fee_ReadBankHeader(uint8 Bank, uint32 *Sequence)
{
    uint8 header[FEE_BANK_HDR_SIZE];

    if (Fee_FlsRead(Fee_BankAddress(Bank), header, FEE_BANK_HDR_SIZE) != E_OK) {
        return FALSE;
    }
    if (Fee_GetU32(&header[0]) != FEE_BANK_MAGIC) {
        return FALSE;
    }
    if (header[8] != FEE_BANK_STATE_VALID) {
        return FALSE;
    }
    if (header[9] != Fee_Crc8(header, 9U)) {
        ++Fee_Statistics.CrcErrors;
        return FALSE;
    }
    *Sequence = Fee_GetU32(&header[4]);
    return TRUE;
}

/**
 * @brief  在记录缓冲区中构造一条记录，返回记录总长。
 */
static uint16 Fee_BuildRecord(uint16 BlockNumber, uint16 Length,
                              const uint8 *Data)
{
    uint32 crc;

    Fee_PutU16(&Fee_RecordBuffer[0], BlockNumber);
    Fee_RecordBuffer[2] = (uint8)Length;
    Fee_RecordBuffer[3] = Fee_Crc8(Fee_RecordBuffer, 3U);
    if (Length > 0U) {
        (void)memcpy(&Fee_RecordBuffer[FEE_RECORD_HEADER_SIZE], Data,
                     (size_t)Length);
    }
    crc = Fee_Crc32(Fee_RecordBuffer,
                    (uint32)FEE_RECORD_HEADER_SIZE + (uint32)Length);
    Fee_PutU32(&Fee_RecordBuffer[FEE_RECORD_HEADER_SIZE + Length], crc);

    return (uint16)((uint32)FEE_RECORD_HEADER_SIZE + (uint32)Length +
                    (uint32)FEE_RECORD_TAIL_SIZE);
}

/**
 * @brief  擦除 bank 并写入指定序号的 bank 头。
 */
static Std_ReturnType Fee_FormatBank(uint8 Bank, uint32 Sequence)
{
    if (Fee_FlsErase(Fee_BankAddress(Bank), FEE_BANK_SIZE) != E_OK) {
        return E_NOT_OK;
    }
    Fee_BuildBankHeader(Sequence);
    return Fee_FlsWrite(Fee_BankAddress(Bank), Fee_RecordBuffer,
                        FEE_BANK_HDR_SIZE);
}

/**
 * @brief  扫描当前 bank 的有效记录并重建 RAM 影子。
 */
static void Fee_ScanBank(void)
{
    uint32 bankAddress = Fee_BankAddress(Fee_ActiveBank);
    uint32 offset = FEE_BANK_HDR_SIZE;
    uint32 storedCrc;
    uint32 computedCrc;
    uint8 tail[FEE_RECORD_TAIL_SIZE];
    uint16 block;
    uint16 length;

    Fee_ScanPending = FALSE;
    Fee_WriteOffset = FEE_BANK_HDR_SIZE;

    while ((offset + (uint32)FEE_RECORD_HEADER_SIZE +
            (uint32)FEE_RECORD_TAIL_SIZE) <= FEE_BANK_SIZE) {
        if (Fee_FlsRead(bankAddress + offset, Fee_ScanBuffer,
                        FEE_RECORD_HEADER_SIZE) != E_OK) {
            break;
        }
        if ((Fee_ScanBuffer[0] == 0xFFU) && (Fee_ScanBuffer[1] == 0xFFU) &&
            (Fee_ScanBuffer[2] == 0xFFU) && (Fee_ScanBuffer[3] == 0xFFU)) {
            break; /* 空白区域，记录到此结束 */
        }
        if (Fee_ScanBuffer[3] !=
            Fee_Crc8(Fee_ScanBuffer, FEE_RECORD_HEADER_SIZE - 1U)) {
            ++Fee_Statistics.InvalidRecords;
            ++Fee_Statistics.CrcErrors;
            break; /* 记录头损坏，后续内容不可信 */
        }

        block = Fee_GetU16(&Fee_ScanBuffer[0]);
        length = (uint16)Fee_ScanBuffer[2];
        if (block >= BSW_CFG_FEE_MAX_BLOCK) {
            break;
        }
        if ((length != 0U) && (length != FEE_CFG_BLOCK_DATA_LENGTH)) {
            break;
        }
        if ((offset + (uint32)FEE_RECORD_HEADER_SIZE + (uint32)length +
             (uint32)FEE_RECORD_TAIL_SIZE) > FEE_BANK_SIZE) {
            break;
        }
        if (length > 0U) {
            if (Fee_FlsRead(bankAddress + offset +
                                (uint32)FEE_RECORD_HEADER_SIZE,
                            &Fee_ScanBuffer[FEE_RECORD_HEADER_SIZE],
                            (uint32)length) != E_OK) {
                break;
            }
        }
        if (Fee_FlsRead(bankAddress + offset +
                            (uint32)FEE_RECORD_HEADER_SIZE + (uint32)length,
                        tail, FEE_RECORD_TAIL_SIZE) != E_OK) {
            break;
        }
        storedCrc = Fee_GetU32(tail);
        computedCrc = Fee_Crc32(Fee_ScanBuffer,
                                (uint32)FEE_RECORD_HEADER_SIZE +
                                    (uint32)length);
        if (storedCrc != computedCrc) {
            ++Fee_Statistics.CrcErrors;
            ++Fee_Statistics.InvalidRecords;
            break; /* 记录不完整（掉电） */
        }

        if (length == 0U) {
            Fee_ShadowValid[block] = FALSE;
        } else {
            (void)memcpy(Fee_ShadowData[block],
                         &Fee_ScanBuffer[FEE_RECORD_HEADER_SIZE],
                         (size_t)length);
            Fee_ShadowValid[block] = TRUE;
        }
        offset += (uint32)FEE_RECORD_HEADER_SIZE + (uint32)length +
                  (uint32)FEE_RECORD_TAIL_SIZE;
        Fee_WriteOffset = offset;
    }
}

/**
 * @brief  若 FastInit 延迟了扫描，则执行一次完整扫描。
 */
static void Fee_EnsureScanned(void)
{
    if (Fee_ScanPending != FALSE) {
        Fee_ScanBank();
    }
}

/**
 * @brief  把有效记录迁移到另一个 bank 并擦除旧 bank。
 */
static Std_ReturnType Fee_MigrateData(void)
{
    uint8 oldBank = Fee_ActiveBank;
    uint8 newBank = (uint8)(oldBank ^ 1U);
    uint32 newSequence = Fee_BankSequence[oldBank] + 1U;
    uint32 offset = FEE_BANK_HDR_SIZE;
    uint16 block;
    uint16 size;

    if (Fee_FlsErase(Fee_BankAddress(newBank), FEE_BANK_SIZE) != E_OK) {
        ++Fee_Statistics.MigrationFailures;
        return E_NOT_OK;
    }

    for (block = 0U; block < BSW_CFG_FEE_MAX_BLOCK; ++block) {
        if (Fee_ShadowValid[block] == FALSE) {
            continue;
        }
        size = Fee_BuildRecord(block, FEE_CFG_BLOCK_DATA_LENGTH,
                               Fee_ShadowData[block]);
        if ((offset + (uint32)size) > FEE_BANK_SIZE) {
            ++Fee_Statistics.MigrationFailures;
            return E_NOT_OK;
        }
        if (Fee_FlsWrite(Fee_BankAddress(newBank) + offset, Fee_RecordBuffer,
                         (uint32)size) != E_OK) {
            ++Fee_Statistics.MigrationFailures;
            return E_NOT_OK;
        }
        offset += (uint32)size;
    }

    /* 记录写完后最后写 bank 头：迁移中断时新 bank 不会被误判为有效。 */
    Fee_BuildBankHeader(newSequence);
    if (Fee_FlsWrite(Fee_BankAddress(newBank), Fee_RecordBuffer,
                     FEE_BANK_HDR_SIZE) != E_OK) {
        ++Fee_Statistics.MigrationFailures;
        return E_NOT_OK;
    }

    if (Fee_FlsErase(Fee_BankAddress(oldBank), FEE_BANK_SIZE) != E_OK) {
        /* 数据已完整迁移，旧 bank 擦除失败不阻塞切换。 */
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_MAIN_FUNCTION,
                       BSW_E_INTERNAL);
    }

    Fee_ActiveBank = newBank;
    Fee_BankSequence[newBank] = newSequence;
    Fee_WriteOffset = offset;
    ++Fee_GCCount;
    ++Fee_Statistics.GcCount;
    ++Fee_Statistics.BankSwitches;
    return E_OK;
}

/**
 * @brief  初始化扫描与 bank 选择。
 */
static void Fee_Setup(boolean FullScan)
{
    boolean ok[FEE_BANK_COUNT];
    uint32 sequence[FEE_BANK_COUNT];
    uint8 i;
    uint8 active;
    uint8 other;
    Std_ReturnType ret = E_OK;

    if (Fls_GetStatus() == FLS_UNINIT) {
        Fls_Init();
    }

    Fee_Status = MEMIF_IDLE;
    Fee_JobResult = MEMIF_JOB_OK;
    Fee_Job.Type = FEE_JOBTYPE_NONE;
    Fee_Job.Block = 0U;
    Fee_Job.Length = 0U;
    Fee_JobState = FEE_STATE_IDLE;
    Fee_JobImageLength = 0U;
    Fee_JobRetry = 0U;
    Fee_GCCount = 0U;
    (void)memset(&Fee_Statistics, 0, sizeof(Fee_Statistics));
    Fee_ScanPending = FALSE;
    Fee_WriteOffset = FEE_BANK_HDR_SIZE;
    sequence[0] = 0U;
    sequence[1] = 0U;
    Fee_BankSequence[0] = 0U;
    Fee_BankSequence[1] = 0U;
    for (i = 0U; i < BSW_CFG_FEE_MAX_BLOCK; ++i) {
        Fee_ShadowValid[i] = FALSE;
    }

    ok[0] = Fee_ReadBankHeader(0U, &sequence[0]);
    ok[1] = Fee_ReadBankHeader(1U, &sequence[1]);

    if ((ok[0] == FALSE) && (ok[1] == FALSE)) {
        /* 首次上电：格式化 bank A。 */
        ret = Fee_FormatBank(0U, 0U);
        active = 0U;
        sequence[0] = 0U;
        sequence[1] = 0U;
    } else if (ok[0] != FALSE) {
        if ((ok[1] == FALSE) ||
            ((sint32)(sequence[0] - sequence[1]) >= 0)) {
            active = 0U;
        } else {
            active = 1U;
        }
    } else {
        active = 1U;
    }

    Fee_ActiveBank = active;
    Fee_BankSequence[0] = sequence[0];
    Fee_BankSequence[1] = sequence[1];

    if (ret != E_OK) {
        Fee_Initialized = FALSE;
        return;
    }

    if (FullScan != FALSE) {
        Fee_ScanBank();
    } else {
        Fee_ScanPending = TRUE;
    }

    other = (uint8)(active ^ 1U);
    if (Fee_FlsErase(Fee_BankAddress(other), FEE_BANK_SIZE) != E_OK) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_INIT, BSW_E_INTERNAL);
    }
    Fee_Initialized = TRUE;
}

/**
 * @brief  结束当前作业。
 */
static void Fee_FinishJob(uint8 Result)
{
    Fee_Status = MEMIF_IDLE;
    Fee_JobResult = Result;
    Fee_Job.Type = FEE_JOBTYPE_NONE;
    Fee_Job.Block = 0U;
    Fee_Job.Length = 0U;
    Fee_JobState = FEE_STATE_IDLE;
    Fee_JobImageLength = 0U;
    Fee_JobRetry = 0U;
}

/**
 * @brief  把已写入的数据提交到 RAM 影子。
 */
static void Fee_CommitWrite(void)
{
    uint8 block = Fee_Job.Block;

    if (Fee_Job.Type == FEE_JOBTYPE_ERASE) {
        Fee_ShadowValid[block] = FALSE;
        ++Fee_Statistics.EraseCount;
    } else {
        (void)memcpy(Fee_ShadowData[block], Fee_JobData,
                     (size_t)FEE_CFG_BLOCK_DATA_LENGTH);
        Fee_ShadowValid[block] = TRUE;
        ++Fee_Statistics.WriteCount;
    }
}

void Fee_Init(void)
{
    Fee_Setup(TRUE);
}

void Fee_FastInit(void)
{
    Fee_Setup(FALSE);
}

Std_ReturnType Fee_Read(uint16 BlockNumber, uint16 BlockOffset,
                        uint8 *DataBufferPtr, uint16 Length)
{
    if (Fee_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_RECEIVE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (BlockNumber >= BSW_CFG_FEE_MAX_BLOCK) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_RECEIVE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (DataBufferPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_RECEIVE, BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    Fee_EnsureScanned();

    if (Length == 0U) {
        return E_OK;
    }
    if ((BlockOffset >= FEE_CFG_BLOCK_DATA_LENGTH) ||
        (Length > (FEE_CFG_BLOCK_DATA_LENGTH - BlockOffset))) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_RECEIVE, BSW_E_PARAM_LENGTH);
        return E_NOT_OK;
    }
    if (Fee_ShadowValid[BlockNumber] == FALSE) {
        return E_NOT_OK;
    }

    (void)memcpy(DataBufferPtr, &Fee_ShadowData[BlockNumber][BlockOffset],
                 (size_t)Length);
    ++Fee_Statistics.ReadCount;
    return E_OK;
}

Std_ReturnType Fee_Write(uint16 BlockNumber, const uint8 *DataBufferPtr)
{
    if (Fee_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_TRANSMIT,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (BlockNumber >= BSW_CFG_FEE_MAX_BLOCK) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_TRANSMIT, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (DataBufferPtr == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_TRANSMIT,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    if (Fee_Status == MEMIF_BUSY) {
        return E_NOT_OK;
    }

    (void)memcpy(Fee_JobData, DataBufferPtr,
                 (size_t)FEE_CFG_BLOCK_DATA_LENGTH);
    Fee_Job.Type = FEE_JOBTYPE_WRITE;
    Fee_Job.Block = (uint8)BlockNumber;
    Fee_Job.Length = (uint16)FEE_CFG_BLOCK_DATA_LENGTH;
    Fee_JobRetry = 0U;
    Fee_Status = MEMIF_BUSY;
    Fee_JobResult = MEMIF_JOB_PENDING;
    Fee_JobState = FEE_STATE_PREPARE;
    return E_OK;
}

Std_ReturnType Fee_Erase(uint16 BlockNumber)
{
    if (Fee_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_SET_MODE,
                       BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (BlockNumber >= BSW_CFG_FEE_MAX_BLOCK) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_SET_MODE, BSW_E_PARAM_ID);
        return E_NOT_OK;
    }
    if (Fee_Status == MEMIF_BUSY) {
        return E_NOT_OK;
    }

    Fee_Job.Type = FEE_JOBTYPE_ERASE;
    Fee_Job.Block = (uint8)BlockNumber;
    Fee_Job.Length = 0U;
    Fee_JobRetry = 0U;
    Fee_Status = MEMIF_BUSY;
    Fee_JobResult = MEMIF_JOB_PENDING;
    Fee_JobState = FEE_STATE_PREPARE;
    return E_OK;
}

uint8 Fee_GetStatus(void)
{
    if (Fee_Initialized == FALSE) {
        return MEMIF_UNINIT;
    }
    return Fee_Status;
}

uint8 Fee_GetJobResult(void)
{
    if (Fee_Initialized == FALSE) {
        return MEMIF_JOB_FAILED;
    }
    return Fee_JobResult;
}

Std_ReturnType Fee_GetStatistics(Fee_StatisticsType *stats)
{
    if (Fee_Initialized == FALSE) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_GET_MODE, BSW_E_PARAM_UNINIT);
        return E_NOT_OK;
    }
    if (stats == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    *stats = Fee_Statistics;
    stats->GcCount = Fee_GCCount;
    return E_OK;
}

void Fee_ResetStatistics(void)
{
    uint32 gc = Fee_GCCount;

    (void)memset(&Fee_Statistics, 0, sizeof(Fee_Statistics));
    Fee_GCCount = gc;
    Fee_Statistics.GcCount = gc;
}

Std_ReturnType Fee_GetCapacity(Fee_CapacityType *capacity)
{
    if (capacity == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_GET_MODE,
                       BSW_E_PARAM_POINTER);
        return E_NOT_OK;
    }
    capacity->MaxBlocks = (uint16)BSW_CFG_FEE_MAX_BLOCK;
    capacity->BlockDataLength = FEE_CFG_BLOCK_DATA_LENGTH;
    capacity->BankSize = FEE_BANK_SIZE;
    capacity->BankCount = FEE_BANK_COUNT;
    return E_OK;
}

uint32 Fee_GetGCCount(void)
{
    return Fee_GCCount;
}

void Fee_MainFunction(void)
{
    uint16 length;
    uint16 size;
    Std_ReturnType ret;

    if (Fee_Initialized == FALSE) {
        return;
    }

    switch (Fee_JobState) {
    case FEE_STATE_PREPARE:
        Fee_EnsureScanned();
        if (Fee_Job.Type == FEE_JOBTYPE_NONE) {
            Fee_JobState = FEE_STATE_IDLE;
            break;
        }
        length = (Fee_Job.Type == FEE_JOBTYPE_ERASE)
                     ? 0U
                     : (uint16)FEE_CFG_BLOCK_DATA_LENGTH;
        size = (uint16)((uint32)FEE_RECORD_HEADER_SIZE + (uint32)length +
                        (uint32)FEE_RECORD_TAIL_SIZE);
        if ((Fee_WriteOffset + (uint32)size) > FEE_BANK_SIZE) {
            if (Fee_MigrateData() != E_OK) {
                Fee_FinishJob(MEMIF_JOB_FAILED);
                break;
            }
        }
        (void)Fee_BuildRecord(Fee_Job.Block, length, Fee_JobData);
        ret = Fee_FlsWrite(Fee_BankAddress(Fee_ActiveBank) + Fee_WriteOffset,
                           Fee_RecordBuffer, (uint32)size);
        if ((ret != E_OK) && (Fee_JobRetry == 0U)) {
            /* 记录区可能存在掉电残留，迁移后重试一次。 */
            Fee_JobRetry = 1U;
            if (Fee_MigrateData() == E_OK) {
                (void)Fee_BuildRecord(Fee_Job.Block, length, Fee_JobData);
                ret = Fee_FlsWrite(
                    Fee_BankAddress(Fee_ActiveBank) + Fee_WriteOffset,
                    Fee_RecordBuffer, (uint32)size);
            }
        }
        if (ret != E_OK) {
            Fee_FinishJob(MEMIF_JOB_FAILED);
            break;
        }
        Fee_JobImageLength = size;
        Fee_JobState = FEE_STATE_WAIT;
        break;

    case FEE_STATE_WAIT:
        Fls_MainFunction();
        if (Fls_GetStatus() == FLS_BUSY) {
            break;
        }
        if (Fls_GetJobResult() == FLS_JOB_OK) {
            Fee_CommitWrite();
            Fee_WriteOffset += (uint32)Fee_JobImageLength;
            Fee_FinishJob(MEMIF_JOB_OK);
        } else {
            Fee_FinishJob(MEMIF_JOB_FAILED);
        }
        break;

    default:
        break;
    }
}

void Fee_GetVersionInfo(Std_VersionInfoType *VersionInfo)
{
    if (VersionInfo == NULL_PTR) {
        BSW_DET_REPORT(BSW_MODULE_ID_FEE, BSW_API_GET_VERSION_INFO,
                       BSW_E_PARAM_POINTER);
        return;
    }
    VersionInfo->vendorID = SMARTCAROS_VENDOR_ID;
    VersionInfo->moduleID = BSW_MODULE_ID_FEE;
    VersionInfo->sw_major_version = SMARTCAROS_SW_MAJOR_VERSION;
    VersionInfo->sw_minor_version = SMARTCAROS_SW_MINOR_VERSION;
    VersionInfo->sw_patch_version = SMARTCAROS_SW_PATCH_VERSION;
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
