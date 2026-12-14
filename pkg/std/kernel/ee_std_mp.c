/**
 * @file    ee_std_mp.c
 * @brief   将 OS-Application 区域切换接到 MPU/PMP 驱动。
 *
 * 该文件提供强符号 osEE_hal_mp_setup_app_ranges，覆盖 protection.c 中的
 * 弱默认实现；按目标架构选择 ARM MPU 或 RISC-V PMP。
 */

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION))

#include "ee_oo_protection.h"

#if (defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__) || \
     defined(__ARM_ARCH_7R__) || defined(__ARM_ARCH_8M__))
#include "Mm_Mpu.h"
#define OSEE_MP_USE_MPU     1
#endif

#if (defined(__riscv))
#include "Mm_Pmp.h"
#define OSEE_MP_USE_PMP     1
#endif

FUNC(void, OS_CODE)
  osEE_hal_mp_setup_app_ranges
(
  VAR(ApplicationType, AUTOMATIC) app_id,
  VAR(OsEE_bool, AUTOMATIC)       enable
)
{
#if (defined(OSEE_MP_USE_MPU))
    if (enable == OSEE_TRUE) {
        (void)Mm_MpuSwitchApp((uint8_t)app_id);
        (void)Mm_MpuEnable();
    } else {
        (void)Mm_MpuDisable();
    }
#elif (defined(OSEE_MP_USE_PMP))
    if (enable == OSEE_TRUE) {
        (void)Mm_PmpSwitchApp((uint8_t)app_id);
        (void)Mm_PmpEnable();
    } else {
        (void)Mm_PmpDisable();
    }
#else
    (void)app_id;
    (void)enable;
#endif
}

#endif /* OSEE_HAS_MEMORY_PROTECTION */
