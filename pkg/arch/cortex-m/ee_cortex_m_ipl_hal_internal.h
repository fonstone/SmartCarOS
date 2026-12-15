/**
 * @file    ee_cortex_m_ipl_hal_internal.h
 * @brief   Cortex-M BASEPRI/PRIMASK level control and priority mapping.
 */

#ifndef OSEE_CORTEX_M_IPL_HAL_INTERNAL_H
#define OSEE_CORTEX_M_IPL_HAL_INTERNAL_H

#include "ee_platform_types.h"
#include "ee_api_types.h"

#ifndef OSEE_CORTEX_M_PRIMASK_BIT
#define OSEE_CORTEX_M_PRIMASK_BIT       0x00000001UL
#endif

#ifndef OSEE_CORTEX_M_BASEPRI_MAX
#define OSEE_CORTEX_M_BASEPRI_MAX       0xFFUL
#endif

#ifndef OSEE_ISR_UNMASKED
#define OSEE_ISR_UNMASKED               0U
#endif

#ifndef OSEE_CORTEX_M_ISR_PRIO_MASK
#define OSEE_CORTEX_M_ISR_PRIO_MASK \
    ((1UL << OSEE_CORTEX_M_ISR_PRIO_BITS) - 1UL)
#endif

OSEE_STATIC_INLINE OsEE_reg osEE_cortex_m_get_primask(void)
{
    OsEE_reg value;
    __asm__ volatile ("mrs %0, primask" : "=r"(value));
    return value;
}

OSEE_STATIC_INLINE void osEE_cortex_m_set_primask(OsEE_reg value)
{
    __asm__ volatile ("msr primask, %0" :: "r"(value) : "memory");
}

OSEE_STATIC_INLINE OsEE_reg osEE_cortex_m_get_basepri(void)
{
    OsEE_reg value;
    __asm__ volatile ("mrs %0, basepri" : "=r"(value));
    return value;
}

OSEE_STATIC_INLINE void osEE_cortex_m_set_basepri(OsEE_reg value)
{
    __asm__ volatile ("msr basepri, %0" :: "r"(value & 0xFFUL) : "memory");
}

#define OSEE_SET_IPL(level) \
    do { \
        OsEE_reg const osee_ipl_value = (OsEE_reg)(level); \
        __asm__ volatile ("msr basepri, %0" :: "r"(osee_ipl_value) : "memory"); \
    } while (0)

#define OSEE_GET_IPL() osEE_cortex_m_get_basepri()

/**
 * Convert a virtual ERIKA ISR2 priority (bit OSEE_ISR2_PRIO_BIT set) to the
 * unshifted Cortex-M hardware priority field (0 = highest urgency).
 */
#define OSEE_ISR2_VIRT_TO_HW_PRIO(virt_prio) \
    ((OsEE_isr_prio)((OSEE_CORTEX_M_ISR_PRIO_MASK - \
      (((OsEE_reg)(virt_prio)) & (OsEE_reg)(~((OsEE_reg)OSEE_ISR2_PRIO_BIT)))) & \
      OSEE_CORTEX_M_ISR_PRIO_MASK))

OSEE_STATIC_INLINE void osEE_hal_set_ipl(TaskPrio virt_prio)
{
    OsEE_reg level;

    if (virt_prio < OSEE_ISR2_PRIO_BIT) {
        level = (OsEE_reg)(OSEE_ISR_UNMASKED << OSEE_CORTEX_M_ISR_PRIO_SHIFT);
    } else {
        level = (OsEE_reg)(OSEE_ISR2_VIRT_TO_HW_PRIO(virt_prio) <<
                           OSEE_CORTEX_M_ISR_PRIO_SHIFT);
    }
    OSEE_SET_IPL(level);
}

OSEE_STATIC_INLINE OsEE_reg osEE_hal_prepare_ipl(OsEE_reg flags,
                                                 TaskPrio virt_prio)
{
    OsEE_reg basepri;
    OsEE_reg primask;

    if (virt_prio < OSEE_ISR2_PRIO_BIT) {
        basepri = (OsEE_reg)(OSEE_ISR_UNMASKED << OSEE_CORTEX_M_ISR_PRIO_SHIFT);
    } else {
        basepri = (OsEE_reg)(OSEE_ISR2_VIRT_TO_HW_PRIO(virt_prio) <<
                             OSEE_CORTEX_M_ISR_PRIO_SHIFT);
    }
    primask = flags & OSEE_CORTEX_M_PRIMASK_BIT;
    return (((basepri & 0xFFUL) << 8U) | primask);
}

OSEE_STATIC_INLINE OsEE_reg osEE_cortex_m_ipl_encode(OsEE_reg basepri,
                                                     OsEE_reg primask)
{
    return (((basepri & 0xFFUL) << 8U) | (primask & OSEE_CORTEX_M_PRIMASK_BIT));
}

OSEE_STATIC_INLINE OsEE_reg osEE_cortex_m_ipl_basepri(OsEE_reg flags)
{
    return ((flags >> 8U) & 0xFFUL);
}

OSEE_STATIC_INLINE OsEE_reg osEE_cortex_m_ipl_primask(OsEE_reg flags)
{
    return (flags & OSEE_CORTEX_M_PRIMASK_BIT);
}

#endif /* OSEE_CORTEX_M_IPL_HAL_INTERNAL_H */
