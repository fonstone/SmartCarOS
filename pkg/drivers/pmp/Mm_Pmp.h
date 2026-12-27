/**
 * @file    Mm_Pmp.h
 * @brief   SmartCarOs RISC-V PMP 驱动（16 项物理内存保护）。
 */

#ifndef MM_PMP_H
#define MM_PMP_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MM_PMP_MAX_REGIONS      ((uint8_t)16U)

#define MM_PMP_ATTR_R           ((uint32_t)0x1U)
#define MM_PMP_ATTR_W           ((uint32_t)0x2U)
#define MM_PMP_ATTR_X           ((uint32_t)0x4U)
#define MM_PMP_ATTR_NAPOT       ((uint32_t)0x8U)

typedef struct Mm_PmpRegionType_tag {
    uintptr_t base;
    uint32_t  size;
    uint32_t  attributes;
    uint8_t   enabled;
} Mm_PmpRegionType;

int32_t Mm_PmpInit(void);
int32_t Mm_PmpSetRegion(uint8_t index, uintptr_t base, uint32_t size,
                        uint32_t attributes);
int32_t Mm_PmpClearRegion(uint8_t index);
int32_t Mm_PmpEnable(void);
int32_t Mm_PmpDisable(void);
int Mm_PmpIsEnabled(void);
int32_t Mm_PmpSwitchApp(uint8_t appId);
const Mm_PmpRegionType *Mm_PmpGetRegion(uint8_t index);

/* 目标板 HAL（弱符号）。 */
int32_t Mm_PmpHalProgram(uint8_t index, uintptr_t base, uint32_t size,
                         uint32_t attributes);
int32_t Mm_PmpHalClearRegion(uint8_t index);
int32_t Mm_PmpHalEnable(void);
int32_t Mm_PmpHalDisable(void);
int32_t Mm_PmpHalGetAppRegion(uint8_t appId, uint8_t index, uintptr_t *base,
                              uint32_t *size, uint32_t *attributes);

#ifdef __cplusplus
}
#endif

#endif /* MM_PMP_H */
