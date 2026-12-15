/**
 * @file    ee_mcu_irq.h
 * @brief   NXP S32K3xx interrupt source map (ISR1/ISR2 inter-core slots).
 */

#ifndef OSEE_S32K3XX_MCU_IRQ_H
#define OSEE_S32K3XX_MCU_IRQ_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K3XX)

#include "ee_platform_types.h"
#include "ee_cortex_m_soc_override.h"

/* The multicore inter-OS-application interrupts are mapped to INT0/INT1
 * (ISR1 at priority 1, ISR2 at the maximum priority). */
#define OSEE_S32K3XX_INT0_SRC_ID        16U
#define OSEE_S32K3XX_INT1_SRC_ID        17U
#define OSEE_S32K3XX_INT0_IRQ           0U
#define OSEE_S32K3XX_INT1_IRQ           1U
#define OSEE_S32K3XX_INT0_PRIO          1U
#define OSEE_S32K3XX_INT1_PRIO          0x0FU

#define OSEE_S32K3XX_IRQ_COUNT          240U
#define OSEE_S32K3XX_ISR1_IRQ           OSEE_S32K3XX_INT0_IRQ
#define OSEE_S32K3XX_ISR2_IRQ           OSEE_S32K3XX_INT1_IRQ

#define OSEE_S32K3XX_STM0_IRQ           86U
#define OSEE_S32K3XX_STM1_IRQ           87U
#define OSEE_S32K3XX_WKPU_IRQ           88U

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_S32K3XX_MCU_IRQ_H */
