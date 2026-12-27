/**
 * @file    Mm_Smmu.h
 * @brief   SmartCarOs SMMUv3 驱动（StreamID → STE → CD → 页表）。
 *
 * 外设作为独立地址空间：每个 StreamID 一份 STE，STE 指向上下文描述符，
 * 上下文描述符保存 stage-1 页表基址。映射使用 4KB 粒度。
 */

#ifndef MM_SMMU_H
#define MM_SMMU_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 最大 StreamID 数。 */
#define MM_SMMU_MAX_STREAMS     ((uint32_t)64U)
/** @brief 4KB 页。 */
#define MM_SMMU_PAGE_SIZE       ((uint64_t)0x1000ULL)

/** @brief 属性：只读 / 读写 / 可执行 / 设备。 */
#define MM_SMMU_ATTR_RO         ((uint32_t)0x1U)
#define MM_SMMU_ATTR_RW         ((uint32_t)0x2U)
#define MM_SMMU_ATTR_XN         ((uint32_t)0x4U)
#define MM_SMMU_ATTR_DEVICE     ((uint32_t)0x8U)
#define MM_SMMU_ATTR_DEFAULT    ((uint32_t)(MM_SMMU_ATTR_RW | MM_SMMU_ATTR_XN))

/**
 * @brief  初始化 SMMU。
 * @param  base      SMMU 寄存器基址（0 表示仅构建表，不写硬件）。
 * @param  pool      页表/STE/CD 池。
 * @param  poolBytes 池字节数。
 */
int32_t Mm_SmmuInit(uintptr_t base, void *pool, size_t poolBytes);

/**
 * @brief  建立 StreamID 的 IOVA → PA 映射。
 */
int32_t Mm_SmmuMap(uint32_t streamId, uint64_t iova, uint64_t pa,
                   uint64_t size, uint32_t attributes);

/**
 * @brief  解除映射。
 */
int32_t Mm_SmmuUnmap(uint32_t streamId, uint64_t iova, uint64_t size);

/**
 * @brief  查询映射。
 */
int32_t Mm_SmmuQuery(uint32_t streamId, uint64_t iova, uint64_t *p_pa,
                     uint32_t *p_attributes);

/**
 * @brief  使能 SMMU。
 */
int32_t Mm_SmmuEnable(void);

/**
 * @brief  关闭 SMMU。
 */
int32_t Mm_SmmuDisable(void);

/**
 * @brief  查询是否使能。
 */
int Mm_SmmuIsEnabled(void);

/**
 * @brief  取指定 StreamID 的 STE 地址（调试用）。
 */
volatile uint64_t *Mm_SmmuGetSte(uint32_t streamId);

/**
 * @brief  取指定 StreamID 的 CD 地址（调试用）。
 */
volatile uint64_t *Mm_SmmuGetCd(uint32_t streamId);

#ifdef __cplusplus
}
#endif

#endif /* MM_SMMU_H */
