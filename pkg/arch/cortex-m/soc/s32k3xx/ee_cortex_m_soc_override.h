/**
 * @file    ee_cortex_m_soc_override.h
 * @brief   NXP S32K3xx (multicore Cortex-M7) SoC override hooks.
 */

#ifndef OSEE_CORTEX_M_SOC_OVERRIDE_H
#define OSEE_CORTEX_M_SOC_OVERRIDE_H

#ifndef OS_EE_ARCH_CORTEX_M_S32K3XX
#define OS_EE_ARCH_CORTEX_M_S32K3XX 1
#endif

#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#ifdef OSEE_SINGLECORE
#undef OSEE_SINGLECORE
#endif

#undef OSEE_CORTEX_M_SOC_NAME
#undef OSEE_CORTEX_M_SYSTEM_CLOCK_HZ
#define OSEE_CORTEX_M_SOC_NAME          "s32k3xx"
#define OSEE_CORTEX_M_ISR_PRIO_BITS     4U
#define OSEE_CORTEX_M_SYSTEM_CLOCK_HZ   160000000UL
#define OSEE_CORTEX_M_MPU_ENABLE        1

#ifndef OSEE_USED_CORES
#define OSEE_USED_CORES                 3U
#endif
#ifndef OSEE_CORE_NUMBER
#define OSEE_CORE_NUMBER                3U
#endif
#ifndef OSEE_CORE_ID_VALID_MASK
#define OSEE_CORE_ID_VALID_MASK         0x07U
#endif
#ifndef OSEE_SPINLOCK_NUMBER
#define OSEE_SPINLOCK_NUMBER            16U
#endif

/* Multicore descriptors are selected from the SoC core ID. */
#define OSEE_GET_CURR_CORE_OVERRIDE     1

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_CORTEX_M_SOC_OVERRIDE_H */
