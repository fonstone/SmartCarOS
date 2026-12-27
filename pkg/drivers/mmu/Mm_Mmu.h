/**
 * @file    Mm_Mmu.h
 * @brief   SmartCarOs AArch64 MMU driver（4KB granule，三级页表）。
 *
 * 提供 1GB block → 2MB block → 4KB page 的逐级拆分映射；
 * 页表从调用方提供的静态池分配，不使用动态内存。
 */

#ifndef MM_MMU_H
#define MM_MMU_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 页表项类型。 */
typedef uint64_t Mm_MmuEntryType;

/** @brief 4KB 页大小。 */
#define MM_PAGE_SIZE            ((uint64_t)0x1000ULL)
/** @brief 2MB block 大小。 */
#define MM_BLOCK_SIZE_2M        ((uint64_t)0x200000ULL)
/** @brief 1GB block 大小。 */
#define MM_BLOCK_SIZE_1G        ((uint64_t)0x40000000ULL)

/** @brief 描述符类型位。 */
#define MM_DESC_VALID           ((Mm_MmuEntryType)0x1ULL)
#define MM_DESC_TABLE           ((Mm_MmuEntryType)0x3ULL)
#define MM_DESC_BLOCK           ((Mm_MmuEntryType)0x1ULL)
#define MM_DESC_PAGE            ((Mm_MmuEntryType)0x3ULL)

/** @brief 地址字段掩码。 */
#define MM_ADDR_MASK            ((Mm_MmuEntryType)0x0000FFFFFFFFF000ULL)

/** @brief MAIR 属性索引。 */
#define MM_ATTR_IDX_DEVICE      ((uint64_t)0ULL)
#define MM_ATTR_IDX_NORMAL_WB   ((uint64_t)1ULL)
#define MM_ATTR_IDX_NORMAL_WT   ((uint64_t)2ULL)
#define MM_ATTR_IDX_NORMAL_NC   ((uint64_t)3ULL)

/** @brief 访问权限。 */
#define MM_ATTR_AP_RW_EL1       ((uint64_t)0ULL << 6)
#define MM_ATTR_AP_RW_ALL       ((uint64_t)1ULL << 6)
#define MM_ATTR_AP_RO_EL1       ((uint64_t)2ULL << 6)
#define MM_ATTR_AP_RO_ALL       ((uint64_t)3ULL << 6)

/** @brief 共享域。 */
#define MM_ATTR_SH_NONE         ((uint64_t)0ULL << 8)
#define MM_ATTR_SH_OUTER        ((uint64_t)2ULL << 8)
#define MM_ATTR_SH_INNER        ((uint64_t)3ULL << 8)

/** @brief 访问标志 / 执行权限。 */
#define MM_ATTR_AF              ((uint64_t)1ULL << 10)
#define MM_ATTR_nG              ((uint64_t)1ULL << 11)
#define MM_ATTR_PXN             ((uint64_t)1ULL << 53)
#define MM_ATTR_UXN             ((uint64_t)1ULL << 54)
#define MM_ATTR_XN              ((uint64_t)1ULL << 55)

/** @brief 组合属性：普通内存可读写、可执行。 */
#define MM_ATTR_NORMAL_RWX      ((MM_ATTR_IDX_NORMAL_WB << 2) | MM_ATTR_AP_RW_EL1 | \
                                 MM_ATTR_SH_INNER | MM_ATTR_AF)
/** @brief 组合属性：普通内存只读。 */
#define MM_ATTR_NORMAL_RO       ((MM_ATTR_IDX_NORMAL_WB << 2) | MM_ATTR_AP_RO_EL1 | \
                                 MM_ATTR_SH_INNER | MM_ATTR_AF | MM_ATTR_XN)
/** @brief 组合属性：设备内存。 */
#define MM_ATTR_DEVICE_RW       ((MM_ATTR_IDX_DEVICE << 2) | MM_ATTR_AP_RW_EL1 | \
                                 MM_ATTR_SH_NONE | MM_ATTR_AF | MM_ATTR_XN | MM_ATTR_PXN)
/** @brief 组合属性：普通内存不可执行。 */
#define MM_ATTR_NORMAL_NX       ((MM_ATTR_IDX_NORMAL_WB << 2) | MM_ATTR_AP_RW_EL1 | \
                                 MM_ATTR_SH_INNER | MM_ATTR_AF | MM_ATTR_XN | MM_ATTR_PXN)

/**
 * @brief  初始化 MMU 页表池。
 * @param  pool      页表池起始地址（4KB 对齐）。
 * @param  poolBytes 页表池字节数，必须为 4KB 的整数倍。
 * @return 0 成功，负值失败。
 */
int32_t Mm_MmuInit(void *pool, size_t poolBytes);

/**
 * @brief  建立映射（自动按 1GB/2MB/4KB 选择粒度）。
 * @param  virt       虚拟地址（4KB 对齐）。
 * @param  phys       物理地址。
 * @param  size       映射长度（字节）。
 * @param  attributes MM_ATTR_* 组合。
 * @return 0 成功，负值失败。
 */
int32_t Mm_MmuMap(uint64_t virt, uint64_t phys, uint64_t size,
                  uint64_t attributes);

/**
 * @brief  仅更新已有叶子项属性（自动拆分大块）。
 */
int32_t Mm_MmuUpdateMap(uint64_t virt, uint64_t size, uint64_t attributes);

/**
 * @brief  解除映射（写入无效描述符，自动拆分大块）。
 */
int32_t Mm_MmuUnmap(uint64_t virt, uint64_t size);

/**
 * @brief  查询虚地址映射信息。
 * @param  virt  虚拟地址。
 * @param  pPhys 物理地址输出（可空）。
 * @param  pAttr 属性输出（可空）。
 * @param  pSize 所在映射粒度输出（可空）。
 * @return 0 命中，负值未映射。
 */
int32_t Mm_MmuQuery(uint64_t virt, uint64_t *pPhys, uint64_t *pAttr,
                    uint64_t *pSize);

/**
 * @brief  读取页表基址（TTBR0）。
 */
uint64_t *Mm_MmuGetBase(void);

/**
 * @brief  使能 MMU（目标端；主机编译为空）。
 */
void Mm_MmuEnable(void);

/**
 * @brief  关闭 MMU。
 */
void Mm_MmuDisable(void);

/**
 * @brief  查询 MMU 是否使能。
 */
int Mm_MmuIsEnabled(void);

#ifdef __cplusplus
}
#endif

#endif /* MM_MMU_H */
