/**
 * @file    ee_oo_multicore.c
 * @brief   多核启动/关机实现。
 */

#include "ee_oo_multicore.h"

#if (!defined(OSEE_SINGLECORE))

#include "ee_hal_internal.h"

#define OSEE_MC_SHUTDOWN_SIGNAL     ((uint8_t)1U)

static OsEE_CoreStateType osEE_core_state[OSEE_CORE_NUMBER];
static uint32_t osEE_ar_core_mask;
static uint32_t osEE_non_ar_core_mask;
static uint8_t osEE_cores_started;
static OsEE_bool osEE_shutdown_requested;

#if defined(__GNUC__)
#define OSEE_MC_WEAK    __attribute__((weak))
#else
#define OSEE_MC_WEAK
#endif

OSEE_MC_WEAK OsEE_bool osEE_mc_hal_start_core(CoreIdType core_id)
{
    (void)core_id;
    return OSEE_TRUE;
}

OSEE_MC_WEAK void osEE_mc_hal_signal_core(CoreIdType core_id, uint8_t reason)
{
    (void)core_id;
    (void)reason;
}

OSEE_MC_WEAK void osEE_mc_hal_shutdown(void)
{
    /* 目标板在此关中断/停机。 */
}

void osEE_multicore_init(void)
{
    CoreIdType core;

    for (core = 0U; core < (CoreIdType)OSEE_CORE_NUMBER; ++core) {
        osEE_core_state[core] = OSEE_CORE_OFF;
    }
    osEE_core_state[0] = OSEE_CORE_STARTED;
    osEE_ar_core_mask = 1UL;
    osEE_non_ar_core_mask = 0UL;
    osEE_cores_started = 1U;
    osEE_shutdown_requested = OSEE_FALSE;
}

FUNC(StatusType, OS_CODE)
  StartCore
(
  VAR(CoreIdType, AUTOMATIC) CoreID,
  P2VAR(StatusType, AUTOMATIC, OS_APPL_DATA) Status
)
{
    if (CoreID >= (CoreIdType)OSEE_CORE_NUMBER) {
        return E_OS_ID;
    }
    if (osEE_shutdown_requested == OSEE_TRUE) {
        return E_OS_STATE;
    }
    if (osEE_core_state[CoreID] != OSEE_CORE_OFF) {
        return E_OS_STATE;
    }

    osEE_core_state[CoreID] = OSEE_CORE_STARTING;
    if (osEE_mc_hal_start_core(CoreID) == OSEE_FALSE) {
        osEE_core_state[CoreID] = OSEE_CORE_OFF;
        return E_OS_CORE;
    }

    osEE_core_state[CoreID] = OSEE_CORE_STARTED;
    osEE_ar_core_mask |= ((uint32_t)1UL << CoreID);
    ++osEE_cores_started;
    if (Status != NULL) {
        *Status = E_OK;
    }
    return E_OK;
}

FUNC(StatusType, OS_CODE)
  StartNonAutosarCore
(
  VAR(CoreIdType, AUTOMATIC) CoreID
)
{
    if (CoreID >= (CoreIdType)OSEE_CORE_NUMBER) {
        return E_OS_ID;
    }
    if (osEE_core_state[CoreID] != OSEE_CORE_OFF) {
        return E_OS_STATE;
    }

    osEE_core_state[CoreID] = OSEE_CORE_STARTED;
    osEE_non_ar_core_mask |= ((uint32_t)1UL << CoreID);
    if (osEE_mc_hal_start_core(CoreID) == OSEE_FALSE) {
        osEE_core_state[CoreID] = OSEE_CORE_OFF;
        osEE_non_ar_core_mask &= ~((uint32_t)1UL << CoreID);
        return E_OS_CORE;
    }
    return E_OK;
}

FUNC(uint8_t, OS_CODE)
  GetNumberOfActivatedCores
(
  void
)
{
    return osEE_cores_started;
}

FUNC(void, OS_CODE)
  ShutdownAllCores
(
  VAR(StatusType, AUTOMATIC) Error
)
{
    CoreIdType core;

    (void)Error;
    osEE_shutdown_requested = OSEE_TRUE;

    for (core = 0U; core < (CoreIdType)OSEE_CORE_NUMBER; ++core) {
        if ((core != 0U) && (osEE_core_state[core] == OSEE_CORE_STARTED)) {
            osEE_mc_hal_signal_core(core, OSEE_MC_SHUTDOWN_SIGNAL);
        }
        osEE_core_state[core] = OSEE_CORE_SHUTDOWN;
    }
    osEE_cores_started = 0U;

    osEE_mc_hal_shutdown();
}

OsEE_CoreStateType osEE_multicore_get_state(CoreIdType core_id)
{
    if (core_id >= (CoreIdType)OSEE_CORE_NUMBER) {
        return OSEE_CORE_OFF;
    }
    return osEE_core_state[core_id];
}

#endif /* !OSEE_SINGLECORE */
