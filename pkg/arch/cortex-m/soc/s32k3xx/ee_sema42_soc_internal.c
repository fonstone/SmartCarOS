/**
 * @file    ee_sema42_soc_internal.c
 * @brief   NXP S32K3xx SEMA42 gate wrapper implementation.
 */

#include "ee_internal.h"
#include "ee_sema42_soc_internal.h"
#include "ee_cortex_m_sema42.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

void osEE_sema42_init(void)
{
    osEE_cortex_m_sema42_reset_all();
}

OsEE_bool osEE_sema42_try_lock(uint8_t gate)
{
    return osEE_cortex_m_sema42_try_lock(gate);
}

void osEE_sema42_lock(uint8_t gate)
{
    osEE_cortex_m_sema42_lock(gate);
}

void osEE_sema42_unlock(uint8_t gate)
{
    osEE_cortex_m_sema42_unlock(gate);
}

uint8_t osEE_sema42_get_owner(uint8_t gate)
{
    return osEE_cortex_m_sema42_get_owner(gate);
}
#else
#error Unsupported SOC!
#endif
