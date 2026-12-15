/**
 * @file    ee_arch_compiler_ghs.h
 * @brief   Cortex-M Green Hills compiler definitions.
 */

#ifndef OSEE_ARCH_COMPILER_GHS_H
#define OSEE_ARCH_COMPILER_GHS_H

#define OSEE_CORTEX_M_COMPILER_GHS 1
#define OSEE_INIT __attribute__((constructor))
#ifndef OSEE_CORTEX_M_WEAK
#define OSEE_CORTEX_M_WEAK __attribute__((weak))
#endif

#endif /* OSEE_ARCH_COMPILER_GHS_H */
