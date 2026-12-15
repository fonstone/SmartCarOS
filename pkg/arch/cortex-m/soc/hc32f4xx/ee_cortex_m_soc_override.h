/**
 * @file    ee_cortex_m_soc_override.h
 * @brief   HDSC HC32F4xx (HC32F4A0, single-core) SoC overrides.
 */

#ifndef OSEE_CORTEX_M_SOC_OVERRIDE_H
#define OSEE_CORTEX_M_SOC_OVERRIDE_H

#ifndef OS_EE_ARCH_CORTEX_M_HC32F4XX
#define OS_EE_ARCH_CORTEX_M_HC32F4XX 1
#endif

#if defined(OS_EE_ARCH_CORTEX_M_HC32F4XX)

#ifndef OSEE_SINGLECORE
#define OSEE_SINGLECORE
#endif

#undef OSEE_CORTEX_M_SOC_NAME
#undef OSEE_CORTEX_M_SYSTEM_CLOCK_HZ
#define OSEE_CORTEX_M_SOC_NAME          "hc32f4xx"
#define OSEE_CORTEX_M_ISR_PRIO_BITS     4U
#define OSEE_CORTEX_M_SYSTEM_CLOCK_HZ   240000000UL
#define OSEE_CORTEX_M_MPU_ENABLE        1

#define OSEE_HC32F4XX_SOC_HC32F4A0      1

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_CORTEX_M_SOC_OVERRIDE_H */
