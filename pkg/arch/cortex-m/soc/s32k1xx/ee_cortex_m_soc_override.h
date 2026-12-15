/**
 * @file    ee_cortex_m_soc_override.h
 * @brief   NXP S32K1xx (single-core Cortex-M4F) SoC override hooks.
 */

#ifndef OSEE_CORTEX_M_SOC_OVERRIDE_H
#define OSEE_CORTEX_M_SOC_OVERRIDE_H

#ifndef OS_EE_ARCH_CORTEX_M_S32K1XX
#define OS_EE_ARCH_CORTEX_M_S32K1XX 1
#endif

#if defined(OS_EE_ARCH_CORTEX_M_S32K1XX)

#ifndef OSEE_SINGLECORE
#define OSEE_SINGLECORE
#endif

#undef OSEE_CORTEX_M_SOC_NAME
#undef OSEE_CORTEX_M_SYSTEM_CLOCK_HZ
#define OSEE_CORTEX_M_SOC_NAME          "s32k1xx"
#define OSEE_CORTEX_M_ISR_PRIO_BITS     4U
#define OSEE_CORTEX_M_SYSTEM_CLOCK_HZ   80000000UL
#define OSEE_CORTEX_M_MPU_ENABLE        1

#define OSEE_S32K1XX_FEATURE_WDOG       1U

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_CORTEX_M_SOC_OVERRIDE_H */
