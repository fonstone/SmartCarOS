/**
 * @file    ee_cortex_m_mpu_internal.h
 * @brief   ARMv7-M PMSAv7 MPU register driver.
 */

#ifndef OSEE_CORTEX_M_MPU_INTERNAL_H
#define OSEE_CORTEX_M_MPU_INTERNAL_H

#include "ee_platform_types.h"

#define OSEE_MPU_V7_TYPE          0xE000ED90UL
#define OSEE_MPU_V7_CTRL          0xE000ED94UL
#define OSEE_MPU_V7_RNR           0xE000ED98UL
#define OSEE_MPU_V7_RBAR          0xE000ED9CUL
#define OSEE_MPU_V7_RASR          0xE000EDA0UL
#define OSEE_MPU_V7_CTRL_ENABLE   0x00000001UL
#define OSEE_MPU_V7_CTRL_HFNMIENA 0x00000002UL
#define OSEE_MPU_V7_CTRL_PRIVDEFENA 0x00000004UL

void osEE_cortex_m_mpu_v7_init(void);
void osEE_cortex_m_mpu_v7_enable(void);
void osEE_cortex_m_mpu_v7_disable(void);
OsEE_bool osEE_cortex_m_mpu_v7_set_region(uint8_t region, uintptr_t base,
                                          uint32_t size, uint32_t attr);
uint32_t osEE_cortex_m_mpu_v7_get_type(void);

#endif /* OSEE_CORTEX_M_MPU_INTERNAL_H */
