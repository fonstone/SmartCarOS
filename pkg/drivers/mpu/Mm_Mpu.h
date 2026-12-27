/**
 * @file    Mm_Mpu.h
 * @brief   SmartCarOs MPU 驱动（ARMv7-M/R 区域保护）。
 *
 * 提供 16 个区域的配置、使能与按应用切换。目标板通过弱 HAL
 * `Mm_MpuHalProgram` 落地到具体 MPU 寄存器；ARMv7-M 提供默认实现。
 */

#ifndef MM_MPU_H
#define MM_MPU_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 最大区域数。 */
#define MM_MPU_MAX_REGIONS      ((uint8_t)16U)

/** @brief 区域属性位。 */
#define MM_MPU_ATTR_ENABLE      ((uint32_t)0x00000001UL)
#define MM_MPU_ATTR_RW          ((uint32_t)0x00000002UL)
#define MM_MPU_ATTR_RO          ((uint32_t)0x00000004UL)
#define MM_MPU_ATTR_XN          ((uint32_t)0x00000008UL)
#define MM_MPU_ATTR_DEVICE      ((uint32_t)0x00000010UL)
#define MM_MPU_ATTR_NORMAL      ((uint32_t)0x00000020UL)

/** @brief 区域描述。 */
typedef struct Mm_MpuRegionType_tag {
    uintptr_t base;
    uint32_t  size;
    uint32_t  attributes;
    uint8_t   enabled;
} Mm_MpuRegionType;

/** @brief 初始化区域表。 */
int32_t Mm_MpuInit(void);

/** @brief 配置一个区域。 */
int32_t Mm_MpuSetRegion(uint8_t index, uintptr_t base, uint32_t size,
                        uint32_t attributes);

/** @brief 关闭并清空一个区域。 */
int32_t Mm_MpuClearRegion(uint8_t index);

/** @brief 使能/关闭 MPU。 */
int32_t Mm_MpuEnable(void);
int32_t Mm_MpuDisable(void);
int Mm_MpuIsEnabled(void);

/** @brief 按应用切换区域。 */
int32_t Mm_MpuSwitchApp(uint8_t appId);

/** @brief 读取区域（调试用）。 */
const Mm_MpuRegionType *Mm_MpuGetRegion(uint8_t index);

/* 目标板 HAL（弱符号）。 */
int32_t Mm_MpuHalProgram(uint8_t index, uintptr_t base, uint32_t size,
                         uint32_t attributes);
int32_t Mm_MpuHalClearRegion(uint8_t index);
int32_t Mm_MpuHalEnable(void);
int32_t Mm_MpuHalDisable(void);
int32_t Mm_MpuHalGetAppRegion(uint8_t appId, uint8_t index, uintptr_t *base,
                              uint32_t *size, uint32_t *attributes);

#ifdef __cplusplus
}
#endif

#endif /* MM_MPU_H */
