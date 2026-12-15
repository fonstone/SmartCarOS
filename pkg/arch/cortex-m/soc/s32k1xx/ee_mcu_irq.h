/**
 * @file    ee_mcu_irq.h
 * @brief   NXP S32K1xx interrupt vector map (partial, key sources).
 */

#ifndef OSEE_S32K1XX_MCU_IRQ_H
#define OSEE_S32K1XX_MCU_IRQ_H

#include "ee_cortex_m_soc_override.h"
#if defined(OS_EE_ARCH_CORTEX_M_S32K1XX)

#include "ee_platform_types.h"

#define OSEE_S32K1XX_IRQ_COUNT          240U

/* DMA0..15 = 16..31 */
#define OSEE_S32K1XX_DMA_IRQ(n)         (16U + (n))
#define OSEE_S32K1XX_DMA0_IRQ           16U
#define OSEE_S32K1XX_DMA1_IRQ           17U
#define OSEE_S32K1XX_DMA2_IRQ           18U
#define OSEE_S32K1XX_DMA3_IRQ           19U
#define OSEE_S32K1XX_DMA4_IRQ           20U
#define OSEE_S32K1XX_DMA5_IRQ           21U
#define OSEE_S32K1XX_DMA6_IRQ           22U
#define OSEE_S32K1XX_DMA7_IRQ           23U
#define OSEE_S32K1XX_DMA8_IRQ           24U
#define OSEE_S32K1XX_DMA9_IRQ           25U
#define OSEE_S32K1XX_DMA10_IRQ          26U
#define OSEE_S32K1XX_DMA11_IRQ          27U
#define OSEE_S32K1XX_DMA12_IRQ          28U
#define OSEE_S32K1XX_DMA13_IRQ          29U
#define OSEE_S32K1XX_DMA14_IRQ          30U
#define OSEE_S32K1XX_DMA15_IRQ          31U

/* LPI2C/LPUART/LPSPI (assignment mirrors the S32K1xx IRQ map ranges). */
#define OSEE_S32K1XX_LPI2C0_IRQ         32U
#define OSEE_S32K1XX_LPUART0_IRQ        33U
#define OSEE_S32K1XX_LPUART1_IRQ        34U
#define OSEE_S32K1XX_LPSPI0_IRQ         35U
#define OSEE_S32K1XX_LPSPI1_IRQ         36U
#define OSEE_S32K1XX_LPI2C1_IRQ         37U
#define OSEE_S32K1XX_LPUART2_IRQ        38U

/* LPIT0 channels = 64..67 */
#define OSEE_S32K1XX_LPIT0_CH0_IRQ      64U
#define OSEE_S32K1XX_LPIT0_CH1_IRQ      65U
#define OSEE_S32K1XX_LPIT0_CH2_IRQ      66U
#define OSEE_S32K1XX_LPIT0_CH3_IRQ      67U

/* PORTx pin interrupts = 75..79 */
#define OSEE_S32K1XX_PORTA_IRQ          75U
#define OSEE_S32K1XX_PORTB_IRQ          76U
#define OSEE_S32K1XX_PORTC_IRQ          77U
#define OSEE_S32K1XX_PORTD_IRQ          78U
#define OSEE_S32K1XX_PORTE_IRQ          79U

/* Software interrupt / wakeup and QSPI */
#ifndef SWI_EXCEPTION
#define SWI_EXCEPTION                   80U
#endif
#define OSEE_S32K1XX_SWI_EXCEPTION      80U
#define OSEE_S32K1XX_SWI_IRQ            80U
#define OSEE_S32K1XX_QSPI_IRQ           81U
#define OSEE_S32K1XX_QSPI_RX_IRQ        82U
#define OSEE_S32K1XX_QSPI_TX_IRQ        83U

/* ENET = 88..93 */
#define OSEE_S32K1XX_ENET_68_IRQ        88U
#define OSEE_S32K1XX_ENET_ISO_TMR_IRQ   89U
#define OSEE_S32K1XX_ENET_TX_IRQ        90U
#define OSEE_S32K1XX_ENET_RX_IRQ        91U
#define OSEE_S32K1XX_ENET_ERR_IRQ       92U
#define OSEE_S32K1XX_ENET_WAKE_IRQ      93U

/* FlexCAN0/1/2 = 94..112 */
#define OSEE_S32K1XX_CAN0_ORed_0_15_MB_IRQ 94U
#define OSEE_S32K1XX_CAN0_IRQ              94U
#define OSEE_S32K1XX_CAN1_ORed_0_15_MB_IRQ 100U
#define OSEE_S32K1XX_CAN1_IRQ              100U
#define OSEE_S32K1XX_CAN2_ORed_0_15_MB_IRQ 106U
#define OSEE_S32K1XX_CAN2_IRQ              106U
#define OSEE_S32K1XX_CAN_ERR_IRQ           112U

/* FTM0..FTM7 OVF/CH = 115..162 (5 channel slots + OVF per device).
 * FTM0_OVF=120, FTM1_OVF=126, ..., FTM7_OVF=162. */
#define OSEE_S32K1XX_FTM_CH_IRQ(n, ch)  (115U + ((uint32_t)(n) * 6UL) + (ch))
#define OSEE_S32K1XX_FTM_OVF_IRQ(n)     (120U + ((uint32_t)(n) * 6UL))
#define OSEE_S32K1XX_FTM0_CH0_IRQ       115U
#define OSEE_S32K1XX_FTM0_CH1_IRQ       116U
#define OSEE_S32K1XX_FTM0_CH2_IRQ       117U
#define OSEE_S32K1XX_FTM0_CH3_IRQ       118U
#define OSEE_S32K1XX_FTM0_CH4_IRQ       119U
#define OSEE_S32K1XX_FTM0_OVF_IRQ       120U
#define OSEE_S32K1XX_FTM1_CH0_IRQ       121U
#define OSEE_S32K1XX_FTM1_CH1_IRQ       122U
#define OSEE_S32K1XX_FTM1_CH2_IRQ       123U
#define OSEE_S32K1XX_FTM1_CH3_IRQ       124U
#define OSEE_S32K1XX_FTM1_CH4_IRQ       125U
#define OSEE_S32K1XX_FTM1_OVF_IRQ       126U
#define OSEE_S32K1XX_FTM2_OVF_IRQ       132U
#define OSEE_S32K1XX_FTM3_OVF_IRQ       138U
#define OSEE_S32K1XX_FTM4_OVF_IRQ       144U
#define OSEE_S32K1XX_FTM5_OVF_IRQ       150U
#define OSEE_S32K1XX_FTM6_OVF_IRQ       156U
#define OSEE_S32K1XX_FTM7_OVF_IRQ       162U

#define OSEE_S32K1XX_FTM_SYSTEM_TIMER   OSEE_S32K1XX_FTM0_OVF_IRQ

#else
#error Unsupported SOC!
#endif
#endif /* OSEE_S32K1XX_MCU_IRQ_H */
