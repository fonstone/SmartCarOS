/**
 * @file    Xcp.h
 * @brief   SmartCarOs XCP on CAN 标定协议（Universal Measurement and Calibration Protocol）。
 *
 * 模块提供命令通道（CTO）解析、标定页读写、DAQ 采样与资源保护。
 * 所有报文统一经 Xcp_Transmit 交给下层；目标板以弱函数 Xcp_Hal_Transmit 驱动 CAN。
 */

#ifndef XCP_H
#define XCP_H

#include "Std_Types.h"
#include "Bsw_Config.h"
#include "ComStack_Types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*==============================================================================
 * 协议常量
 *============================================================================*/
/** @brief XCP 协议版本。 */
#define XCP_PROTOCOL_VERSION            ((uint8)0x01U)
/** @brief XCP 传输层版本。 */
#define XCP_TRANSPORT_VERSION           ((uint8)0x01U)

/** @brief 命令报文 PID。 */
#define XCP_PID_COMMAND                 ((uint8)0xFFU)
/** @brief 肯定响应 PID。 */
#define XCP_PID_RESPONSE                ((uint8)0xFEU)
/** @brief 错误报文 PID。 */
#define XCP_PID_ERROR                   ((uint8)0xFDU)
/** @brief 事件报文 PID。 */
#define XCP_PID_EVENT                   ((uint8)0xFCU)
/** @brief 否定响应标志。 */
#define XCP_ERR_NEGATIVE                ((uint8)0xFEU)

/*==============================================================================
 * XCP on CAN 报文格式
 *----------------------------------------------------------------------------
 *  CTO 帧 = [PID][CMD][参数...]，最长 8 字节，MAX_CTO 含 PID。
 *  Xcp_RxIndication 去掉 PID 后把命令包交给分发器，各命令参数布局：
 *    CONNECT             : CMD, mode
 *    GET_STATUS/SYNCH    : CMD
 *    GET_ID              : CMD, mode
 *    GET_SEED            : CMD, mode, resource
 *    UNLOCK              : CMD, n(=4), key(4)
 *    SET_MTA             : CMD, reserved, address(4)
 *    UPLOAD              : CMD, n
 *    SHORT_UPLOAD        : CMD, n, reserved, address(4)
 *    DOWNLOAD            : CMD, n, data(n)
 *    SHORT_DOWNLOAD      : CMD, n, address(4), data(n)
 *    SET_DAQ_PTR         : CMD, list, entry, bitOffset
 *    WRITE_DAQ           : CMD, bitOffset, size, address(4)
 *    SET_DAQ_LIST_MODE   : CMD, mode, list(2), event(2), prescaler
 *    START_STOP_DAQ_LIST : CMD, mode, list(2)
 *    START_STOP_SYNCH    : CMD, mode
 *    GET_DAQ_SIZE        : CMD, reserved, list(2)
 *    SET_CAL_PAGE        : CMD, mode, reserved, address(4)
 *    GET_CAL_PAGE        : CMD, mode, reserved
 *    PROGRAM_START       : CMD, reserved
 *    PROGRAM_CLEAR       : CMD, range(2), address(4)
 *    PROGRAM             : CMD, n, data(n)
 *    PROGRAM_RESET       : CMD
 *============================================================================*/

/*==============================================================================
 * 命令码
 *============================================================================*/
#define XCP_CMD_CONNECT                 ((uint8)0xFFU)
#define XCP_CMD_DISCONNECT              ((uint8)0xFEU)
#define XCP_CMD_GET_STATUS              ((uint8)0xFDU)
#define XCP_CMD_SYNCH                   ((uint8)0xFCU)
#define XCP_CMD_GET_ID                  ((uint8)0xFAU)
#define XCP_CMD_GET_SEED                ((uint8)0xF8U)
#define XCP_CMD_UNLOCK                  ((uint8)0xF7U)
#define XCP_CMD_SET_MTA                 ((uint8)0xF6U)
#define XCP_CMD_UPLOAD                  ((uint8)0xF5U)
#define XCP_CMD_SHORT_UPLOAD            ((uint8)0xF4U)
#define XCP_CMD_DOWNLOAD                ((uint8)0xF0U)
#define XCP_CMD_SHORT_DOWNLOAD          ((uint8)0xEDU)
#define XCP_CMD_SET_CAL_PAGE            ((uint8)0xEBU)
#define XCP_CMD_GET_CAL_PAGE            ((uint8)0xEAU)
#define XCP_CMD_SET_DAQ_PTR             ((uint8)0xE2U)
#define XCP_CMD_WRITE_DAQ               ((uint8)0xE1U)
#define XCP_CMD_SET_DAQ_LIST_MODE       ((uint8)0xE0U)
#define XCP_CMD_START_STOP_DAQ_LIST     ((uint8)0xDEU)
#define XCP_CMD_START_STOP_SYNCH        ((uint8)0xDDU)
#define XCP_CMD_GET_DAQ_SIZE            ((uint8)0xDAU)
#define XCP_CMD_PROGRAM_START           ((uint8)0xD2U)
#define XCP_CMD_PROGRAM_CLEAR           ((uint8)0xD1U)
#define XCP_CMD_PROGRAM                 ((uint8)0xD0U)
#define XCP_CMD_PROGRAM_RESET           ((uint8)0xCFU)
#define XCP_CMD_PROGRAM_VERIFY          ((uint8)0xCEU)

/*==============================================================================
 * 错误码（否定响应携带）
 *============================================================================*/
#define XCP_ERR_CMD_SYNTAX              ((uint8)0x00U)
#define XCP_ERR_CMD_BUSY                ((uint8)0x01U)
#define XCP_ERR_DAQ_ACTIVE              ((uint8)0x02U)
#define XCP_ERR_CMD_UNKNOWN             ((uint8)0x03U)
#define XCP_ERR_OUT_OF_RANGE            ((uint8)0x04U)
#define XCP_ERR_WRITE_PROTECTED         ((uint8)0x05U)
#define XCP_ERR_ACCESS_DENIED           ((uint8)0x06U)
#define XCP_ERR_ACCESS_LOCKED           ((uint8)0x07U)
#define XCP_ERR_PAGE_NOT_VALID          ((uint8)0x08U)
#define XCP_ERR_MODE_NOT_VALID          ((uint8)0x09U)
#define XCP_ERR_SEGMENT_NOT_VALID       ((uint8)0x0AU)
#define XCP_ERR_SEQUENCE                ((uint8)0x0BU)
#define XCP_ERR_DAQ_CONFIG              ((uint8)0x0CU)
#define XCP_ERR_MEMORY_OVERFLOW         ((uint8)0x0DU)
#define XCP_ERR_GENERIC                 ((uint8)0x0EU)
#define XCP_ERR_VERIFY                  ((uint8)0x0FU)

/*==============================================================================
 * 资源与保护位
 *============================================================================*/
/** @brief 标定/寻址资源（CAL/PAG）。 */
#define XCP_RESOURCE_CAL_PAG            ((uint8)0x01U)
/** @brief DAQ 资源。 */
#define XCP_RESOURCE_DAQ                ((uint8)0x02U)
/** @brief STIM 资源。 */
#define XCP_RESOURCE_STIM               ((uint8)0x04U)
/** @brief 编程（PGM）资源。 */
#define XCP_RESOURCE_PGM                ((uint8)0x08U)

/** @brief 已连接。 */
#define XCP_STATUS_CONNECTED            ((uint8)0x01U)
/** @brief 存在运行中的 DAQ 列表。 */
#define XCP_STATUS_DAQ_RUNNING          ((uint8)0x02U)
/** @brief 处于编程会话。 */
#define XCP_STATUS_PROGRAMMING          ((uint8)0x04U)

/*==============================================================================
 * 规模配置
 *============================================================================*/
/** @brief 命令通道最大报文长度（字节，CAN CTO）。 */
#define XCP_MAX_CTO                     ((uint8)8U)
/** @brief 数据通道最大报文长度（字节，CAN DTO）。 */
#define XCP_MAX_DTO                     ((uint8)8U)
/** @brief 以太网 XCP 单帧最大长度（字节）。 */
#define XCP_MAX_FRAME_LEN               ((uint16)1500U)
/** @brief 以太网 XCP 标准 UDP 端口。 */
#define XCP_ETH_UDP_PORT                ((uint16)5555U)
/** @brief 单次 DAQ 时间戳字段长度（字节）。 */
#define XCP_DAQ_TIMESTAMP_LEN           ((uint8)4U)
/** @brief DAQ 列表数量。 */
#define XCP_DAQ_LIST_COUNT              ((uint8)BSW_CFG_XCP_MAX_DAQ_LIST)
/** @brief 每个 DAQ 列表的条目数量。 */
#define XCP_DAQ_ENTRY_COUNT             ((uint8)16U)
/** @brief 标定页数量。 */
#define XCP_CAL_PAGE_COUNT              ((uint8)2U)
/** @brief 单个标定页容量（字节）。 */
#define XCP_CAL_PAGE_SIZE               ((uint16)256U)
/** @brief 标定页模拟内存基地址。 */
#define XCP_CAL_BASE_ADDRESS            ((uint32)0x10000000UL)
/** @brief 编程缓冲区容量（字节）。 */
#define XCP_PROGRAM_SIZE                ((uint16)256U)
/** @brief 编程缓冲区模拟基地址。 */
#define XCP_PROGRAM_BASE_ADDRESS        ((uint32)0x20000000UL)

/*==============================================================================
 * DAQ 模式
 *============================================================================*/
/** @brief 交替采样模式。 */
#define XCP_DAQ_MODE_ALTERNATE          ((uint8)0x01U)
/** @brief 方向位：STIM。 */
#define XCP_DAQ_MODE_STIM               ((uint8)0x02U)
/** @brief 时间戳模式。 */
#define XCP_DAQ_MODE_TIMESTAMP          ((uint8)0x10U)
/** @brief 允许的模式位集合。 */
#define XCP_DAQ_MODE_ALL                ((uint8)0x13U)

/** @brief 停止 DAQ 列表。 */
#define XCP_START_MODE_STOP             ((uint8)0x00U)
/** @brief 启动 DAQ 列表。 */
#define XCP_START_MODE_START            ((uint8)0x01U)
/** @brief 选中 DAQ 列表。 */
#define XCP_START_MODE_SELECT           ((uint8)0x02U)

/** @brief 同步停止全部 DAQ 列表。 */
#define XCP_SYNCH_STOP_ALL              ((uint8)0x00U)
/** @brief 同步启动已选中的列表。 */
#define XCP_SYNCH_START_SELECTED        ((uint8)0x01U)
/** @brief 同步停止已选中的列表。 */
#define XCP_SYNCH_STOP_SELECTED         ((uint8)0x02U)

/*==============================================================================
 * 数据类型
 *============================================================================*/
/** @brief 单个 DAQ 条目的地址扩展段（兼容字段，默认 0）。 */
typedef uint8 Xcp_AddrExtType;

/** @brief 传输层类型。 */
typedef uint8 Xcp_TransportType;
#define XCP_TRANSPORT_CAN               ((Xcp_TransportType)0U)
#define XCP_TRANSPORT_ETH               ((Xcp_TransportType)1U)

/** @brief 会话状态。 */
#define XCP_SESSION_DISCONNECTED        ((uint8)0U)
#define XCP_SESSION_CONNECTED           ((uint8)1U)
#define XCP_SESSION_PGM_ACTIVE          ((uint8)2U)

/** @brief DAQ 条目：一个被周期采样的标定量。 */
typedef struct Xcp_DaqEntryType_tag {
    uint32  address;        /**< 标定量地址。 */
    uint8   size;           /**< 字节数（1..4）。 */
    uint8   bitOffset;      /**< DTO 内位偏移（要求 8 位对齐）。 */
    boolean used;           /**< 条目已配置。 */
    Xcp_AddrExtType addrExt; /**< 地址扩展段。 */
} Xcp_DaqEntryType;

/** @brief DAQ 列表：最多 16 个条目，按周期或事件通道采样。 */
typedef struct Xcp_DaqListType_tag {
    Xcp_DaqEntryType entries[XCP_DAQ_ENTRY_COUNT];  /**< 条目配置。 */
    uint32  samples[XCP_DAQ_ENTRY_COUNT];           /**< 最近一次采样值。 */
    uint16  eventChannel;                           /**< 事件通道号。 */
    uint8   mode;                                   /**< 模式位。 */
    uint8   prescaler;                              /**< 分频系数（>=1）。 */
    uint8   priority;                               /**< 列表优先级。 */
    uint8   entryPtr;                               /**< 写条目指针。 */
    uint8   entryCount;                             /**< 已配置条目数。 */
    uint8   cycleCounter;                           /**< 分频计数。 */
    boolean selected;                               /**< 已被同步选中。 */
    boolean running;                                /**< 正在运行。 */
    uint16  cycleTimeMs;                            /**< 周期（ms），0=事件触发。 */
    uint16  cycleTimerMs;                           /**< 周期计时器（ms）。 */
    boolean enableTimestamp;                        /**< 是否附加时间戳。 */
    boolean periodicEnabled;                        /**< 周期/主函数触发使能。 */
    uint32  timestamp;                              /**< 最近一次采样时间戳。 */
} Xcp_DaqListType;

/** @brief DAQ 列表运行配置（周期/事件/优先级/时间戳）。 */
typedef struct Xcp_DaqListConfigType_tag {
    uint16  cycleTimeMs;    /**< 周期触发周期（ms），0 表示仅事件触发。 */
    uint16  eventChannel;   /**< 事件触发通道号。 */
    uint8   prescaler;      /**< 主函数周期分频系数（1..255）。 */
    uint8   priority;       /**< 列表优先级。 */
    boolean enableTimestamp; /**< 是否在 DTO 尾部附加 4 字节时间戳。 */
} Xcp_DaqListConfigType;

/** @brief XCP 运行统计。 */
typedef struct Xcp_StatisticsType_tag {
    uint32 RxCommands;
    uint32 TxResponses;
    uint32 TxErrors;
    uint32 DaqFrames;
    uint32 DaqTriggered;
    uint32 ProgramOps;
    uint32 VerifyOps;
    uint32 UnlockFails;
    uint32 ProtectedRejects;
} Xcp_StatisticsType;

/*==============================================================================
 * 公开 API
 *============================================================================*/
/** @brief 初始化 XCP 从站（复位会话、标定页与 DAQ 配置）。 */
void Xcp_Init(void);
/** @brief 反初始化 XCP 从站并停止全部 DAQ 列表。 */
void Xcp_DeInit(void);
/** @brief 周期主函数：推进 DAQ 采样并按分频发送 DTO。 */
void Xcp_MainFunction(void);

/**
 * @brief  发送一个 XCP 报文。
 * @param  txPduId     下层 PDU 标识。
 * @param  pduInfoPtr  报文内容。
 * @return E_OK 表示已交给下层。
 */
Std_ReturnType Xcp_Transmit(PduIdType txPduId, const PduInfoType *pduInfoPtr);

/**
 * @brief  接收一个 XCP 报文（命令通道入口）。
 * @param  rxPduId     下层 PDU 标识，用作响应的发送通道。
 * @param  pduInfoPtr  报文内容，首字节为 PID。
 */
void Xcp_RxIndication(PduIdType rxPduId, const PduInfoType *pduInfoPtr);

/** @brief 建立会话（等价于收到 CONNECT，资源默认锁定）。 */
Std_ReturnType Xcp_Connect(void);
/** @brief 结束会话并停止全部 DAQ 列表。 */
Std_ReturnType Xcp_Disconnect(void);

/**
 * @brief  切换活动标定页。
 * @param  page 页号（0：工作页，1：参考页）。
 * @return E_OK 表示切换成功。
 */
Std_ReturnType Xcp_SetCalibrationPage(uint8 page);

/**
 * @brief  从活动标定页读取数据。
 * @param  address 标定区地址。
 * @param  data    输出缓冲。
 * @param  length  字节数（1..255）。
 * @return E_OK 表示读取成功。
 */
Std_ReturnType Xcp_ReadCalibration(uint32 address, uint8 *data, uint8 length);

/**
 * @brief  向活动标定页写入数据。
 * @param  address 标定区地址。
 * @param  data    输入数据。
 * @param  length  字节数（1..255）。
 * @return E_OK 表示写入成功。
 */
Std_ReturnType Xcp_WriteCalibration(uint32 address, const uint8 *data,
                                    uint8 length);

/**
 * @brief  启动一个 DAQ 列表。
 * @param  listId 列表号。
 * @return E_OK 表示已启动。
 */
Std_ReturnType Xcp_StartDaq(uint16 listId);
/**
 * @brief  停止一个 DAQ 列表。
 * @param  listId 列表号。
 * @return E_OK 表示已停止。
 */
Std_ReturnType Xcp_StopDaq(uint16 listId);

/**
 * @brief  读取指定 DAQ 条目的最近采样值。
 * @param  listId 列表号。
 * @param  index  条目号。
 * @return 采样值；参数非法时返回 0。
 */
uint32 Xcp_GetDaqSample(uint16 listId, uint8 index);

/*==============================================================================
 * 扩展 API：传输层 / 内存映射 / 资源保护 / DAQ / PGM / 统计
 *============================================================================*/
/** @brief 选择当前 XCP 传输层（CAN/Ethernet）。 */
Std_ReturnType Xcp_SetTransport(Xcp_TransportType transport);
/** @brief 读取当前传输层类型。 */
Std_ReturnType Xcp_GetTransport(Xcp_TransportType *pTransport);

/** @brief CAN 接收回调（CTO 最大 8 字节）。 */
void Xcp_CanRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 以太网接收回调（CTO 最大 1500 字节）。 */
void Xcp_EthRxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 规范兼容命名别名：CAN 接收回调。 */
void XcpCan_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief 规范兼容命名别名：以太网接收回调。 */
void XcpEth_RxIndication(PduIdType RxPduId, const PduInfoType *PduInfoPtr);
/** @brief CAN 发送接口（校验帧长 <=8）。 */
Std_ReturnType XcpCan_Send(const uint8 *pData, uint16 Len);
/** @brief 以太网发送接口（校验帧长 <=1500）。 */
Std_ReturnType XcpEth_Send(const uint8 *pData, uint16 Len);
/** @brief 按当前选定传输层发送原始 XCP 报文。 */
Std_ReturnType Xcp_TransportSend(const uint8 *pData, uint16 Len);

/** @brief 注册可读写/只读内存区域（供标定或监控指标映射）。 */
Std_ReturnType Xcp_RegisterMemoryRegion(uint32 BaseAddress, uint32 Length,
                                        uint8 *pMemory, boolean Writable,
                                        Xcp_AddrExtType AddrExt);
/** @brief 注销指定基址的内存区域。 */
Std_ReturnType Xcp_UnregisterMemoryRegion(uint32 BaseAddress);
/** @brief 清空运行期内存区域注册表。 */
void Xcp_ClearMemoryRegions(void);
/** @brief 通用内存读取（标定页/编程区/注册区域）。 */
Std_ReturnType Xcp_MemoryRead(uint32 Address, Xcp_AddrExtType AddrExt,
                              uint8 *pData, uint16 Length);
/** @brief 通用内存写入（只读区域返回 E_NOT_OK）。 */
Std_ReturnType Xcp_MemoryWrite(uint32 Address, Xcp_AddrExtType AddrExt,
                               const uint8 *pData, uint16 Length);
/** @brief 设置 MTA 地址与扩展段。 */
Std_ReturnType Xcp_SetMta(uint32 Address, Xcp_AddrExtType AddrExt);
/** @brief 读取 MTA 地址与扩展段。 */
Std_ReturnType Xcp_GetMta(uint32 *pAddress, Xcp_AddrExtType *pAddrExt);
/** @brief 读取当前活动标定页。 */
Std_ReturnType Xcp_GetCalibrationPage(uint8 *pPage);
/** @brief 读取当前资源保护状态位（仍受保护资源）。 */
Std_ReturnType Xcp_GetProtectionStatus(uint8 *pMask);
/** @brief 读取会话状态（XCP_SESSION_*）。 */
Std_ReturnType Xcp_GetSessionState(uint8 *pState);
/** @brief 读取运行统计。 */
Std_ReturnType Xcp_GetStatistics(Xcp_StatisticsType *pStats);
/** @brief 显式锁定指定资源（位掩码 XCP_RESOURCE_*）。 */
Std_ReturnType Xcp_LockResources(uint8 ResourceMask);
/** @brief 诊断会话互斥锁：TRUE 时拒绝 CAL/PGM/DAQ 受保护命令。 */
Std_ReturnType Xcp_SetDiagLock(boolean Lock);
/** @brief 读取诊断会话互斥锁状态。 */
Std_ReturnType Xcp_GetDiagLock(boolean *pLock);

/** @brief 配置 DAQ 列表的周期/事件/分频/优先级/时间戳。 */
Std_ReturnType Xcp_ConfigureDaqList(uint16 ListId,
                                    const Xcp_DaqListConfigType *pConfig);
/** @brief 读取 DAQ 列表运行配置。 */
Std_ReturnType Xcp_GetDaqListConfig(uint16 ListId,
                                    Xcp_DaqListConfigType *pConfig);
/** @brief 配置 DAQ 列表条目（等价于 SET_DAQ_PTR + WRITE_DAQ）。 */
Std_ReturnType Xcp_DaqSetEntry(uint16 ListId, uint8 EntryIndex,
                               uint32 Address, uint8 Size, uint8 BitOffset,
                               Xcp_AddrExtType AddrExt);
/** @brief 事件触发：立即采样并发送匹配事件通道的运行中 DAQ 列表。 */
void Xcp_Daq_TriggerEvent(uint8 EventChannel);

/** @brief 进入编程模式并清空暂存区（需已解锁 PGM 资源）。 */
Std_ReturnType Xcp_ProgramStart(void);
/** @brief 擦除暂存编程区全部或指定范围。 */
Std_ReturnType Xcp_ProgramClear(uint32 Address, uint32 Length);
/** @brief 从当前 MTA 向暂存区写入数据并推进 MTA。 */
Std_ReturnType Xcp_ProgramData(const uint8 *pData, uint8 Length);
/** @brief 校验暂存区 CRC32，pValid 输出是否匹配期望值。 */
Std_ReturnType Xcp_ProgramVerify(uint32 ExpectedCrc, boolean *pValid);
/** @brief 退出编程模式并原子切换暂存区为有效区。 */
Std_ReturnType Xcp_ProgramReset(void);
/** @brief 读取编程区数据（Staging TRUE 读暂存区，FALSE 读有效区）。 */
Std_ReturnType Xcp_ProgramRead(uint32 Address, boolean Staging,
                               uint8 *pData, uint16 Length);
/** @brief 查询编程状态、校验标记与当前有效区编号。 */
Std_ReturnType Xcp_GetProgramStatus(boolean *pProgramming, boolean *pVerified,
                                    uint8 *pActiveBank);

/** @brief 读取版本信息。 */
void Xcp_GetVersionInfo(Std_VersionInfoType *versioninfo);

/**
 * @brief  HAL：发送一个 XCP 报文（弱函数，目标板覆盖）。
 * @param  txPduId     下层 PDU 标识。
 * @param  pduInfoPtr  报文内容。
 * @return E_OK 表示发送成功。
 */
Std_ReturnType Xcp_Hal_Transmit(PduIdType txPduId,
                                const PduInfoType *pduInfoPtr);

#ifdef __cplusplus
}
#endif

#endif /* XCP_H */
