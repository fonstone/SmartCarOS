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
/** @brief 命令通道最大报文长度（字节）。 */
#define XCP_MAX_CTO                     ((uint8)8U)
/** @brief 数据通道最大报文长度（字节）。 */
#define XCP_MAX_DTO                     ((uint8)8U)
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
/** @brief DAQ 条目：一个被周期采样的标定量。 */
typedef struct Xcp_DaqEntryType_tag {
    uint32  address;        /**< 标定量地址。 */
    uint8   size;           /**< 字节数（1..4）。 */
    uint8   bitOffset;      /**< DTO 内位偏移（要求 8 位对齐）。 */
    boolean used;           /**< 条目已配置。 */
} Xcp_DaqEntryType;

/** @brief DAQ 列表：最多 16 个条目，按事件通道采样。 */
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
} Xcp_DaqListType;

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
