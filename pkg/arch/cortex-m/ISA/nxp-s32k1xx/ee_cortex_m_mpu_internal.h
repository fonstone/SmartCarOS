/**
 * @file    ee_cortex_m_mpu_internal.h
 * @brief   NXP S32K1xx MPU integration helpers.
 */

#ifndef OSEE_CORTEX_M_S32K1XX_MPU_INTERNAL_H
#define OSEE_CORTEX_M_S32K1XX_MPU_INTERNAL_H

#include "ee_platform_types.h"

#define OSEE_S32K1XX_MPU_REGION_NUM     8U
#define OSEE_S32K1XX_MPU_REGION_STACK   0U
#define OSEE_S32K1XX_MPU_REGION_CODE    1U
#define OSEE_S32K1XX_MPU_REGION_PERIPH  2U

void osEE_cortex_m_s32k1xx_mpu_init(void);
OsEE_bool osEE_cortex_m_s32k1xx_mpu_set_region(uint8_t region,
                                               uintptr_t base,
                                               uint32_t size,
                                               uint32_t attr);
void osEE_cortex_m_s32k1xx_mpu_enable(void);
void osEE_cortex_m_s32k1xx_mpu_disable(void);

#endif /* OSEE_CORTEX_M_S32K1XX_MPU_INTERNAL_H */
