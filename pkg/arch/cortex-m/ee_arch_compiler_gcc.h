/**
 * @file    ee_arch_compiler_gcc.h
 * @brief   Cortex-M GCC architecture compiler definitions.
 */

#ifndef OSEE_ARCH_COMPILER_GCC_H
#define OSEE_ARCH_COMPILER_GCC_H

#ifndef OSEE_INIT
#define OSEE_INIT
#endif

#ifndef OSEE_CORTEX_M_SECTION
#define OSEE_CORTEX_M_SECTION(section) __attribute__((section(section)))
#endif

#ifndef OSEE_CORTEX_M_WEAK
#define OSEE_CORTEX_M_WEAK __attribute__((weak))
#endif

#ifndef OSEE_CORTEX_M_NAKED
#define OSEE_CORTEX_M_NAKED __attribute__((naked))
#endif

#ifndef OSEE_CORTEX_M_ALIGN
#define OSEE_CORTEX_M_ALIGN(n) __attribute__((aligned(n)))
#endif

#endif /* OSEE_ARCH_COMPILER_GCC_H */
