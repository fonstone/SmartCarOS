/**
 * @file    ee_oo_multicore.c
 * @brief   多核启动/关机实现。
 */

#include "ee_oo_multicore.h"

#if (!defined(OSEE_SINGLECORE))

#include "ee_hal_internal.h"
#include "ee_internal.h"

#define OSEE_MC_SHUTDOWN_SIGNAL     ((uint8_t)1U)

static CoreMaskType osEE_mc_core_mask(CoreIdType core_id)
{
    if ((OsEE_reg)core_id >= (OsEE_reg)(sizeof(CoreMaskType) * 8U)) {
        return (CoreMaskType)0U;
    }
    return (CoreMaskType)((CoreMaskType)1U << core_id);
}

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
    OsEE_KDB *p_kdb = osEE_get_kernel();

    for (core = 0U; core < (CoreIdType)OSEE_CORE_NUMBER; ++core) {
        osEE_core_state[core] = OSEE_CORE_OFF;
    }
    osEE_core_state[0] = OSEE_CORE_STARTED;
    osEE_ar_core_mask = 1UL;
    osEE_non_ar_core_mask = 0UL;
    osEE_cores_started = 1U;
    osEE_shutdown_requested = OSEE_FALSE;
    if (p_kdb != NULL) {
        p_kdb->ar_core_mask = (CoreMaskType)1U;
        p_kdb->ar_shutdown_mask = (CoreMaskType)0U;
        p_kdb->ar_num_core_started = 1U;
    }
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
    {
        OsEE_KDB *p_kdb = osEE_get_kernel();

        if ((p_kdb != NULL) &&
            ((p_kdb->ar_core_mask &
              (CoreMaskType)((CoreMaskType)1U << CoreID)) ==
             (CoreMaskType)0U)) {
            p_kdb->ar_core_mask |=
              (CoreMaskType)((CoreMaskType)1U << CoreID);
            if (p_kdb->ar_num_core_started < OS_CORE_NUM) {
                ++p_kdb->ar_num_core_started;
            }
        }
    }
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
    OsEE_KDB *p_kdb = osEE_get_kernel();

    if (p_kdb != NULL) {
        return (uint8_t)p_kdb->ar_num_core_started;
    }
    return osEE_cores_started;
}

FUNC(void, OS_CODE)
  ShutdownAllCores
(
  VAR(StatusType, AUTOMATIC) Error
)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    CoreIdType core;

    if (osEE_get_curr_core_id() != OS_CORE_ID_MASTER) {
        (void)osEE_ShutdownOS(Error);
        return;
    }

    osEE_shutdown_requested = OSEE_TRUE;
    if (p_kdb != NULL) {
        CoreMaskType others = (CoreMaskType)(p_kdb->ar_core_mask &
            (CoreMaskType)(~osEE_mc_core_mask(OS_CORE_ID_MASTER)));

        for (core = 0U; core < (CoreIdType)OSEE_CORE_NUMBER; ++core) {
            CoreMaskType bit = osEE_mc_core_mask(core);

            if ((others & bit) != (CoreMaskType)0U) {
                osEE_hal_signal_core_shutdown_os(core);
                osEE_mc_hal_signal_core(core, OSEE_MC_SHUTDOWN_SIGNAL);
                osEE_core_state[core] = OSEE_CORE_SHUTDOWN;
            }
        }
    } else {
        for (core = 0U; core < (CoreIdType)OSEE_CORE_NUMBER; ++core) {
            if ((core != 0U) &&
                (osEE_core_state[core] == OSEE_CORE_STARTED)) {
                osEE_hal_signal_core_shutdown_os(core);
                osEE_mc_hal_signal_core(core, OSEE_MC_SHUTDOWN_SIGNAL);
            }
        }
    }

    (void)osEE_ShutdownOS(Error);

    for (core = 0U; core < (CoreIdType)OSEE_CORE_NUMBER; ++core) {
        if (osEE_core_state[core] != OSEE_CORE_OFF) {
            osEE_core_state[core] = OSEE_CORE_SHUTDOWN;
        }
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
