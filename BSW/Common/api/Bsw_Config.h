/**
 * @file    Bsw_Config.h
 * @brief   SmartCarOs BSW 全局配置：模块 ID、实例 ID、能力开关与规模。
 *
 * 所有可裁剪项集中于此；模块内部只读取这些宏，不直接依赖具体数量。
 */

#ifndef BSW_CONFIG_H
#define BSW_CONFIG_H

#include "Std_Types.h"

/*==============================================================================
 * 产品标识
 *============================================================================*/
#define SMARTCAROS_VENDOR_ID            ((uint16)0x5343U)   /* 'SC' */
#define SMARTCAROS_SW_MAJOR_VERSION     ((uint8)3U)
#define SMARTCAROS_SW_MINOR_VERSION     ((uint8)0U)
#define SMARTCAROS_SW_PATCH_VERSION     ((uint8)0U)

/*==============================================================================
 * AUTOSAR 模块 ID
 *============================================================================*/
#define BSW_MODULE_ID_DET               ((uint16)15U)
#define BSW_MODULE_ID_ECUM              ((uint16)10U)
#define BSW_MODULE_ID_BSWM              ((uint16)11U)
#define BSW_MODULE_ID_COMM              ((uint16)12U)
#define BSW_MODULE_ID_NVM               ((uint16)20U)
#define BSW_MODULE_ID_FEE               ((uint16)21U)
#define BSW_MODULE_ID_EA                ((uint16)22U)
#define BSW_MODULE_ID_MEMIF             ((uint16)23U)
#define BSW_MODULE_ID_DCM               ((uint16)53U)
#define BSW_MODULE_ID_DEM               ((uint16)54U)
#define BSW_MODULE_ID_FIM               ((uint16)55U)
#define BSW_MODULE_ID_DLT               ((uint16)56U)
#define BSW_MODULE_ID_CANIF             ((uint16)60U)
#define BSW_MODULE_ID_CANSM             ((uint16)61U)
#define BSW_MODULE_ID_CANTP             ((uint16)62U)
#define BSW_MODULE_ID_CANNM             ((uint16)63U)
#define BSW_MODULE_ID_LINIF             ((uint16)64U)
#define BSW_MODULE_ID_LINSM             ((uint16)65U)
#define BSW_MODULE_ID_LINTP             ((uint16)66U)
#define BSW_MODULE_ID_ETHIF             ((uint16)67U)
#define BSW_MODULE_ID_ETHSM             ((uint16)68U)
#define BSW_MODULE_ID_TCPIP             ((uint16)69U)
#define BSW_MODULE_ID_SOAD              ((uint16)70U)
#define BSW_MODULE_ID_SOMEIP            ((uint16)71U)
#define BSW_MODULE_ID_DOIP              ((uint16)72U)
#define BSW_MODULE_ID_COMXF             ((uint16)73U)
#define BSW_MODULE_ID_COM               ((uint16)50U)
#define BSW_MODULE_ID_PDUR              ((uint16)51U)
#define BSW_MODULE_ID_IPDUM             ((uint16)52U)
#define BSW_MODULE_ID_NM                ((uint16)29U)
#define BSW_MODULE_ID_J1939NM           ((uint16)30U)
#define BSW_MODULE_ID_J1939TP           ((uint16)31U)
#define BSW_MODULE_ID_J1939DCM          ((uint16)32U)
#define BSW_MODULE_ID_SECOC             ((uint16)33U)
#define BSW_MODULE_ID_CSM               ((uint16)34U)
#define BSW_MODULE_ID_CRYIF             ((uint16)35U)
#define BSW_MODULE_ID_KEYM              ((uint16)36U)
#define BSW_MODULE_ID_FVM               ((uint16)37U)
#define BSW_MODULE_ID_IDSM              ((uint16)38U)
#define BSW_MODULE_ID_E2E               ((uint16)39U)
#define BSW_MODULE_ID_STBM              ((uint16)40U)
#define BSW_MODULE_ID_TM                ((uint16)41U)
#define BSW_MODULE_ID_IOHWAB            ((uint16)42U)
#define BSW_MODULE_ID_WDGM              ((uint16)43U)
#define BSW_MODULE_ID_XCP               ((uint16)44U)
#define BSW_MODULE_ID_SCM               ((uint16)45U)
#define BSW_MODULE_ID_VBL               ((uint16)46U)
#define BSW_MODULE_ID_DFS               ((uint16)47U)
#define BSW_MODULE_ID_CRYPTO            ((uint16)48U)
#define BSW_MODULE_ID_DIO               ((uint16)49U)
#define BSW_MODULE_ID_ADC               ((uint16)57U)
#define BSW_MODULE_ID_SPI               ((uint16)58U)
#define BSW_MODULE_ID_GPT               ((uint16)59U)
#define BSW_MODULE_ID_PWM               ((uint16)74U)
#define BSW_MODULE_ID_ICU               ((uint16)75U)

/* 补充模块 ID（仅追加不改既有编号）。 */
#define BSW_MODULE_ID_CAN               ((uint16)80U)
#define BSW_MODULE_ID_LIN               ((uint16)81U)
#define BSW_MODULE_ID_ETH               ((uint16)88U)
#define BSW_MODULE_ID_CANTRCV           ((uint16)89U)
#define BSW_MODULE_ID_CANTSYN           ((uint16)90U)
#define BSW_MODULE_ID_LINTRCV           ((uint16)91U)
#define BSW_MODULE_ID_LINNM             ((uint16)92U)
#define BSW_MODULE_ID_OSEKNM            ((uint16)93U)
#define BSW_MODULE_ID_ETHTSYN           ((uint16)94U)
#define BSW_MODULE_ID_ETHFW             ((uint16)95U)
#define BSW_MODULE_ID_LDCOM             ((uint16)96U)
#define BSW_MODULE_ID_DDS               ((uint16)97U)
#define BSW_MODULE_ID_FLS               ((uint16)98U)
#define BSW_MODULE_ID_EEP               ((uint16)99U)
#define BSW_MODULE_ID_HSTP              ((uint16)100U)
#define BSW_MODULE_ID_ETHTRCV           ((uint16)101U)
#define BSW_MODULE_ID_UDPNM             ((uint16)103U)
#define BSW_MODULE_ID_J1939RM           ((uint16)104U)
#define BSW_MODULE_ID_SOMEIPNM          ((uint16)105U)
#define BSW_MODULE_ID_PNC               ((uint16)106U)
#define BSW_MODULE_ID_BSWVIN            ((uint16)107U)

/*==============================================================================
 * 规模配置（可按 ECU 裁剪）
 *============================================================================*/
#define BSW_CFG_COM_MAX_IPDU            32U
#define BSW_CFG_COM_MAX_SIGNAL          128U
#define BSW_CFG_COM_MAX_IPDU_GROUP      8U
#define BSW_CFG_PDUR_MAX_PDU            64U
#define BSW_CFG_CAN_MAX_CONTROLLER      4U
#define BSW_CFG_CAN_MAX_HOH             32U
#define BSW_CFG_CANIF_MAX_TXPDU         64U
#define BSW_CFG_CANIF_MAX_RXPDU         64U
#define BSW_CFG_CANTP_MAX_CHANNEL       8U
#define BSW_CFG_CANNM_MAX_CHANNEL       4U
#define BSW_CFG_LIN_MAX_CHANNEL         4U
#define BSW_CFG_ETH_MAX_CONTROLLER      2U
#define BSW_CFG_ETHIF_MAX_FRAME         32U
#define BSW_CFG_SOAD_MAX_SOCKET         16U
#define BSW_CFG_TCPIP_MAX_SOCKET        16U
#define BSW_CFG_DOIP_MAX_CONNECTION     4U
#define BSW_CFG_DOIP_MAX_FRAME          1200U
#define BSW_CFG_NVM_MAX_BLOCK           32U
#define BSW_CFG_NVM_JOB_QUEUE_SIZE      24U
#define BSW_CFG_FEE_MAX_BLOCK           32U
#define BSW_CFG_EA_MAX_BLOCK            16U
#define BSW_CFG_DEM_MAX_EVENT           64U
#define BSW_CFG_DEM_MAX_DTC             64U
#define BSW_CFG_TCPIP_MAX_CONNECTIONS   4U
#define BSW_CFG_TCPIP_MAX_BACKLOG       4U
#define BSW_CFG_DLT_TEXT_MAX            64U
#define BSW_CFG_FLS_SECTOR_SIZE         4096U
#define BSW_CFG_FEE_BANK_SIZE           4096U
#define BSW_CFG_FEE_BLOCK_DATA_LENGTH   16U
#define BSW_CFG_EA_BLOCK_DATA_LENGTH    16U
#define BSW_CFG_EA_INSTANCE_COUNT       2U
#define BSW_CFG_EEP_TOTAL_SIZE          2048U
#define BSW_CFG_DCM_MAX_SESSION         4U
#define BSW_CFG_SECOC_MAX_PDU           16U
#define BSW_CFG_CSM_MAX_JOB             16U
#define BSW_CFG_CSM_MAX_SERVICE         8U
#define BSW_CFG_KEYM_MAX_KEY            8U
#define BSW_CFG_CRYIF_MAX_DRV           2U
#define BSW_CFG_CRYIF_JOB_QUEUE_DEPTH   8U
#define BSW_CFG_E2E_MAX_PROFILE         8U
#define BSW_CFG_E2E_MAX_FRAME_LEN       128U
#define BSW_CFG_IDSM_MAX_MONITOR_PDU    16U
#define BSW_CFG_XCP_MAX_DAQ_LIST        8U
#define BSW_CFG_XCP_MAX_MEM_REGION       8U
#define BSW_CFG_OS_APPLICATION_NUM      8U

/*==============================================================================
 * 能力开关
 *============================================================================*/
#ifndef BSW_CFG_DEV_ERROR_DETECT
#define BSW_CFG_DEV_ERROR_DETECT        STD_ON
#endif
#ifndef BSW_CFG_SAFETY_ENABLE
#define BSW_CFG_SAFETY_ENABLE           STD_ON
#endif
#ifndef BSW_CFG_MULTICORE_ENABLE
#define BSW_CFG_MULTICORE_ENABLE        STD_OFF
#endif
#ifndef BSW_CFG_MAIN_FUNCTION_PERIOD_MS
#define BSW_CFG_MAIN_FUNCTION_PERIOD_MS 10U
#endif
#ifndef BSW_CFG_DOIP_TLS_ENABLE
#define BSW_CFG_DOIP_TLS_ENABLE         STD_OFF
#endif
#ifndef BSW_CFG_TCPIP_IPV6_ENABLE
#define BSW_CFG_TCPIP_IPV6_ENABLE       STD_ON
#endif
#ifndef BSW_CFG_DLT_STANDARD_HEADER
#define BSW_CFG_DLT_STANDARD_HEADER     STD_OFF
#endif
#ifndef BSW_CFG_VBL_SIGNATURE_REQUIRED
#define BSW_CFG_VBL_SIGNATURE_REQUIRED  STD_OFF
#endif
#ifndef BSW_CFG_DOIP_TLS_TEST_PSK
#define BSW_CFG_DOIP_TLS_TEST_PSK       STD_ON
#endif

/*==============================================================================
 * 通用 API ID（Det 上报用）
 *============================================================================*/
#define BSW_API_INIT                    ((uint8)0x00U)
#define BSW_API_DEINIT                  ((uint8)0x01U)
#define BSW_API_GET_VERSION_INFO        ((uint8)0x02U)
#define BSW_API_MAIN_FUNCTION           ((uint8)0x03U)
#define BSW_API_SET_MODE                ((uint8)0x04U)
#define BSW_API_GET_MODE                ((uint8)0x05U)
#define BSW_API_TRANSMIT                ((uint8)0x10U)
#define BSW_API_RECEIVE                 ((uint8)0x11U)
#define BSW_API_TX_CONFIRMATION         ((uint8)0x12U)
#define BSW_API_RX_INDICATION           ((uint8)0x13U)
#define BSW_API_TRIGGER_TRANSMIT        ((uint8)0x14U)
#define BSW_API_CANCEL_TRANSMIT         ((uint8)0x15U)

/*==============================================================================
 * 通用错误码
 *============================================================================*/
#define BSW_E_PARAM_POINTER             ((uint8)0x01U)
#define BSW_E_PARAM_CONFIG              ((uint8)0x02U)
#define BSW_E_PARAM_INIT                ((uint8)0x03U)
#define BSW_E_PARAM_UNINIT              ((uint8)0x04U)
#define BSW_E_PARAM_ID                  ((uint8)0x05U)
#define BSW_E_PARAM_VALUE               ((uint8)0x06U)
#define BSW_E_PARAM_MODE                ((uint8)0x07U)
#define BSW_E_PARAM_LENGTH              ((uint8)0x08U)
#define BSW_E_PARAM_STATE               ((uint8)0x09U)
#define BSW_E_INTERNAL                  ((uint8)0x0AU)
#define BSW_E_ACCESS_DENIED             ((uint8)0x0BU)

/*==============================================================================
 * 开发错误检查辅助宏
 *============================================================================*/
#if (BSW_CFG_DEV_ERROR_DETECT == STD_ON)
#include "Det.h"
#define BSW_DET_REPORT(module, api, error) \
    (void)Det_ReportError((module), (uint8)0U, (api), (error))
#else
#define BSW_DET_REPORT(module, api, error) do { } while (0)
#endif

#endif /* BSW_CONFIG_H */
