/**
 * @file    ee_cortex_m_soc_override.h
 * @brief   HiSilicon hi7xxx (hi7501/hi7801, single-core) SoC overrides.
 */

#ifndef OSEE_CORTEX_M_SOC_OVERRIDE_H
#define OSEE_CORTEX_M_SOC_OVERRIDE_H

#ifndef OS_EE_ARCH_CORTEX_M_HI7XXX
#define OS_EE_ARCH_CORTEX_M_HI7XXX 1
#endif

#if defined(OS_EE_ARCH_CORTEX_M_HI7XXX)

#ifndef OSEE_SINGLECORE
#define OSEE_SINGLECORE
#endif

#undef OSEE_CORTEX_M_SOC_NAME
#undef OSEE_CORTEX_M_SYSTEM_CLOCK_HZ
#define OSEE_CORTEX_M_SOC_NAME          "hi7xxx"
#define OSEE_CORTEX_M_ISR_PRIO_BITS     4U
#define OSEE_CORTEX_M_SYSTEM_CLOCK_HZ   200000000UL
#define OSEE_CORTEX_M_MPU_ENABLE        1

#define OSEE_HI7XXX_SOC_HI7501          1
#define OSEE_HI7XXX_SOC_HI7801          2

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_CORTEX_M_SOC_OVERRIDE_H */
