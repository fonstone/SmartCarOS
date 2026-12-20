/**
 * @file    ee_oo_multicore.h
 * @brief   SmartCarOs 多核启动/关机与核状态管理。
 *
 * 提供 StartCore/StartNonAutosarCore/GetNumberOfActivatedCores/
 * ShutdownAllCores；核间信号通过弱 HAL 钩子落到具体 arch。
 */

#ifndef OSEE_OO_MULTICORE_H
#define OSEE_OO_MULTICORE_H

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (!defined(OSEE_SINGLECORE))

#ifndef OSEE_CORE_NUMBER
#ifdef OSEE_USED_CORES
#define OSEE_CORE_NUMBER        OSEE_USED_CORES
#else
#define OSEE_CORE_NUMBER        4U
#endif /* OSEE_USED_CORES */
#endif /* !OSEE_CORE_NUMBER */

/** @brief 核状态。 */
typedef uint8_t OsEE_CoreStateType;
#define OSEE_CORE_OFF           ((OsEE_CoreStateType)0U)
#define OSEE_CORE_STARTING      ((OsEE_CoreStateType)1U)
#define OSEE_CORE_STARTED       ((OsEE_CoreStateType)2U)
#define OSEE_CORE_SHUTDOWN      ((OsEE_CoreStateType)3U)

/** @brief 初始化核状态（核 0 视为已启动）。 */
void osEE_multicore_init(void);

FUNC(StatusType, OS_CODE) StartCore(CoreIdType CoreID,
                                    P2VAR(StatusType, AUTOMATIC, OS_APPL_DATA)
                                      Status);
FUNC(StatusType, OS_CODE) StartNonAutosarCore(CoreIdType CoreID);
FUNC(uint8_t, OS_CODE) GetNumberOfActivatedCores(void);
FUNC(void, OS_CODE) ShutdownAllCores(StatusType Error);

/** @brief 读取核状态（调试用）。 */
OsEE_CoreStateType osEE_multicore_get_state(CoreIdType core_id);

#endif /* !OSEE_SINGLECORE */

#endif /* OSEE_OO_MULTICORE_H */
