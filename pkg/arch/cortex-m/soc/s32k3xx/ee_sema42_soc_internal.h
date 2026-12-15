/**
 * @file    ee_sema42_soc_internal.h
 * @brief   NXP S32K3xx SEMA42 gate wrapper.
 */

#ifndef OSEE_SEMA42_SOC_INTERNAL_H
#define OSEE_SEMA42_SOC_INTERNAL_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"
#include "ee_s32k3xx_soc.h"

#ifndef OSEE_S32K3XX_SEMA42_GATE_NUM
#define OSEE_S32K3XX_SEMA42_GATE_NUM    16U
#endif

void osEE_sema42_init(void);
OsEE_bool osEE_sema42_try_lock(uint8_t gate);
void osEE_sema42_lock(uint8_t gate);
void osEE_sema42_unlock(uint8_t gate);
uint8_t osEE_sema42_get_owner(uint8_t gate);

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_SEMA42_SOC_INTERNAL_H */
