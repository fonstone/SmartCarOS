/**
 * @file    ee_cortex_m_mpu_internal.h
 * @brief   ARMv8-M PMSAv8 MPU register driver.
 */

#ifndef OSEE_CORTEX_M_MPU_V8_INTERNAL_H
#define OSEE_CORTEX_M_MPU_V8_INTERNAL_H

#include "ee_platform_types.h"

#define OSEE_MPU_V8_TYPE          0xE000ED90UL
#define OSEE_MPU_V8_CTRL          0xE000ED94UL
#define OSEE_MPU_V8_RNR           0xE000ED98UL
#define OSEE_MPU_V8_RBAR          0xE000ED9CUL
#define OSEE_MPU_V8_RLAR          0xE000EDA0UL
#define OSEE_MPU_V8_MAIR0         0xE000EDC0UL
#define OSEE_MPU_V8_MAIR1         0xE000EDC4UL

void osEE_cortex_m_mpu_v8_init(void);
void osEE_cortex_m_mpu_v8_enable(void);
void osEE_cortex_m_mpu_v8_disable(void);
OsEE_bool osEE_cortex_m_mpu_v8_set_region(uint8_t region, uintptr_t base,
                                          uint32_t size, uint32_t attr);

#endif /* OSEE_CORTEX_M_MPU_V8_INTERNAL_H */
