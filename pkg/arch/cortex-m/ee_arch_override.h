/**
 * @file    ee_arch_override.h
 * @brief   Cortex-M architecture override hooks.
 *
 * SoC ports may override the defaults below from their
 * ee_cortex_m_soc_override.h.  The standard kernel and std layers only
 * depend on the HAL contract, so no kernel source changes are required
 * when a feature is enabled or trimmed.
 */

#ifndef OSEE_ARCH_OVERRIDE_H
#define OSEE_ARCH_OVERRIDE_H

#ifndef OSEE_CORTEX_M_SOC_NAME
#define OSEE_CORTEX_M_SOC_NAME "generic"
#endif

#ifndef OSEE_CORTEX_M_SYSTEM_CLOCK_HZ
#define OSEE_CORTEX_M_SYSTEM_CLOCK_HZ 48000000UL
#endif

#ifndef SYSTEM_CLOCK_FRQ
#define SYSTEM_CLOCK_FRQ OSEE_CORTEX_M_SYSTEM_CLOCK_HZ
#endif

/* Cortex-M uses the standard change-context layer; this arch provides the
 * hardware save/restore primitives in ee_cortex_m_ctx_hal_internal.S. */
#define OSEE_STACK_CHECK_OVERFLOW_OVERRIDE 1

#endif /* OSEE_ARCH_OVERRIDE_H */
