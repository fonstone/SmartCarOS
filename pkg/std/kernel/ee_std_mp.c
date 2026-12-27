/**
 * @file    ee_std_mp.c
 * @brief   OS-Application memory protection switching and hardware wrappers.
 *
 * Connects the kernel protection layer to the MPU/PMP/MMU/SMMU drivers and
 * implements the task-switch hook that changes the active application context.
 */

#include "ee_cfg.h"
#include "ee_api_types.h"
#include "ee_platform_types.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK)) || \
    (defined(OSEE_HAS_OS_APPLICATIONS)) || \
    (defined(OSEE_HAS_TRUSTED_FUNCTION)) || \
    (defined(OSEE_HAS_PERIPHERAL_PROTECTION))

#include "ee_internal.h"
#include "ee_oo_protection.h"

#if (defined(OSEE_HAS_MPU)) || \
    ((defined(OSEE_HAS_MEMORY_PROTECTION)) && \
     ((defined(__ARM_ARCH_7M__)) || (defined(__ARM_ARCH_7EM__)) || \
      (defined(__ARM_ARCH_7R__)) || (defined(__ARM_ARCH_8M__)) || \
      (defined(__ARM_ARCH_8M_BASE__)) || (defined(__ARM_ARCH_8M_MAIN__))))
#include "Mm_Mpu.h"
#define OSEE_MP_USE_MPU     1
#endif

#if (defined(OSEE_HAS_PMP)) || (defined(OSEE_HAS_MPU)) || \
    ((defined(OSEE_HAS_MEMORY_PROTECTION)) && (defined(__riscv)))
#include "Mm_Pmp.h"
#define OSEE_MP_USE_PMP     1
#endif

static boolean osEE_mp_range_valid(OsEE_addr start, OsEE_addr end,
                                   uintptr_t *p_base, uint32_t *p_size)
{
    uintptr_t s = (uintptr_t)start;
    uintptr_t e = (uintptr_t)end;
    uintptr_t len;

    if ((s == 0U) || (e <= s)) {
        return FALSE;
    }
    len = e - s;
    if (len > 0xFFFFFFFFUL) {
        return FALSE;
    }
    *p_base = s;
    *p_size = (uint32_t)len;
    return TRUE;
}

#if (defined(OSEE_MP_USE_MPU))
static void osEE_mpu_configure_app(const OsEE_AppDB *p_db,
                                   ApplicationType app_id)
{
    uint8_t region = 0U;
    uintptr_t base;
    uint32_t size;
    int32_t ret;

    if ((p_db != NULL) &&
        (osEE_mp_range_valid(p_db->code_start, p_db->code_end,
                             &base, &size) != FALSE)) {
        ret = Mm_MpuSetRegion(region, base, size,
                              MM_MPU_ATTR_ENABLE | MM_MPU_ATTR_RO |
                              MM_MPU_ATTR_NORMAL);
        if (ret == 0) {
            ++region;
        }
    }
    if ((p_db != NULL) &&
        (osEE_mp_range_valid(p_db->data_start, p_db->data_end,
                             &base, &size) != FALSE)) {
        ret = Mm_MpuSetRegion(region, base, size,
                              MM_MPU_ATTR_ENABLE | MM_MPU_ATTR_RW |
                              MM_MPU_ATTR_XN | MM_MPU_ATTR_NORMAL);
        if (ret == 0) {
            ++region;
        }
    }
    if ((p_db != NULL) &&
        (osEE_mp_range_valid(p_db->periph_start, p_db->periph_end,
                             &base, &size) != FALSE)) {
        ret = Mm_MpuSetRegion(region, base, size,
                              MM_MPU_ATTR_ENABLE | MM_MPU_ATTR_RW |
                              MM_MPU_ATTR_XN | MM_MPU_ATTR_DEVICE);
        if (ret == 0) {
            ++region;
        }
    }
    while (region < MM_MPU_MAX_REGIONS) {
        (void)Mm_MpuClearRegion(region);
        ++region;
    }
    if (region == 0U) {
        (void)Mm_MpuSwitchApp((uint8_t)app_id);
    }
}
#endif /* OSEE_MP_USE_MPU */

#if (defined(OSEE_MP_USE_PMP))
static void osEE_pmp_configure_app(const OsEE_AppDB *p_db,
                                   ApplicationType app_id)
{
    uint8_t region = 0U;
    uintptr_t base;
    uint32_t size;
    int32_t ret;

    if ((p_db != NULL) &&
        (osEE_mp_range_valid(p_db->code_start, p_db->code_end,
                             &base, &size) != FALSE)) {
        ret = Mm_PmpSetRegion(region, base, size,
                              MM_PMP_ATTR_R | MM_PMP_ATTR_X |
                              MM_PMP_ATTR_NAPOT);
        if (ret == 0) {
            ++region;
        }
    }
    if ((p_db != NULL) &&
        (osEE_mp_range_valid(p_db->data_start, p_db->data_end,
                             &base, &size) != FALSE)) {
        ret = Mm_PmpSetRegion(region, base, size,
                              MM_PMP_ATTR_R | MM_PMP_ATTR_W |
                              MM_PMP_ATTR_NAPOT);
        if (ret == 0) {
            ++region;
        }
    }
    if ((p_db != NULL) &&
        (osEE_mp_range_valid(p_db->periph_start, p_db->periph_end,
                             &base, &size) != FALSE)) {
        ret = Mm_PmpSetRegion(region, base, size,
                              MM_PMP_ATTR_R | MM_PMP_ATTR_W |
                              MM_PMP_ATTR_NAPOT);
        if (ret == 0) {
            ++region;
        }
    }
    while (region < MM_PMP_MAX_REGIONS) {
        (void)Mm_PmpClearRegion(region);
        ++region;
    }
    if (region == 0U) {
        (void)Mm_PmpSwitchApp((uint8_t)app_id);
    }
}
#endif /* OSEE_MP_USE_PMP */

FUNC(void, OS_CODE)
  osEE_hal_mp_setup_app_ranges
(
  VAR(ApplicationType, AUTOMATIC) app_id,
  VAR(OsEE_bool, AUTOMATIC)       enable
)
{
    const OsEE_AppDB *p_db;

    if (enable == OSEE_FALSE) {
#if (defined(OSEE_MP_USE_MPU))
        (void)Mm_MpuDisable();
#endif
#if (defined(OSEE_MP_USE_PMP))
        (void)Mm_PmpDisable();
#endif
        return;
    }

    p_db = osEE_app_get_db(app_id);
#if (defined(OSEE_MP_USE_MPU))
    osEE_mpu_configure_app(p_db, app_id);
    (void)Mm_MpuEnable();
#endif
#if (defined(OSEE_MP_USE_PMP))
    osEE_pmp_configure_app(p_db, app_id);
    (void)Mm_PmpEnable();
#endif
    (void)app_id;
    (void)p_db;
}

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION))
FUNC(void, OS_CODE)
  osEE_hal_mp_setup_ranges
(
  P2VAR(OsEE_CDB, AUTOMATIC, OS_APPL_DATA) p_cdb,
  P2VAR(OsEE_TDB, AUTOMATIC, OS_APPL_DATA) p_tdb
)
{
    ApplicationType app;
    const OsEE_AppDB *p_db;
    OsEE_bool enable = OSEE_FALSE;

    if (p_tdb == NULL) {
        return;
    }
    app = GetApplicationID((TaskType)p_tdb->tid);
    if (app >= (ApplicationType)OS_APP_MAX_NUM) {
        return;
    }
    p_db = osEE_app_get_db(app);
    if (p_db == NULL) {
        return;
    }
    if ((p_db->is_memory_protected != FALSE) &&
        (osEE_get_application_state(app) == APP_STATE_ACCESSIBLE)) {
        enable = OSEE_TRUE;
    }
    osEE_set_current_application(app);
    if ((p_cdb != NULL) && (p_cdb->p_ccb != NULL)) {
        p_cdb->p_ccb->p_curr_app = NULL;
        /* Keep CCB app context in sync even for remote core descriptors. */
        if (app < (ApplicationType)OS_APP_MAX_NUM) {
            osEE_set_current_application(app);
        }
    }
    osEE_hal_mp_setup_app_ranges(app, enable);
}
#endif /* memory/service protection */

#else /* protection API not enabled: keep hardware wrappers compilable */

#endif /* protection/memory feature gates */

#if (defined(OSEE_HAS_MMU))
#include "Mm_Mmu.h"

int32_t osEE_mmu_init(void *pool, uint32_t pool_bytes)
{
    return Mm_MmuInit(pool, (size_t)pool_bytes);
}

Std_ReturnType osEE_mmu_map(uint32_t virt_addr, uint32_t phys_addr,
                            uint32_t size, uint32_t attr)
{
    return (Mm_MmuMap((uint64_t)virt_addr, (uint64_t)phys_addr,
                      (uint64_t)size, (uint64_t)attr) == 0)
               ? E_OK : E_NOT_OK;
}

Std_ReturnType osEE_mmu_update_attr(uint32_t virt_addr, uint32_t attr)
{
    return (Mm_MmuUpdateMap((uint64_t)virt_addr, MM_PAGE_SIZE,
                            (uint64_t)attr) == 0)
               ? E_OK : E_NOT_OK;
}

Std_ReturnType osEE_mmu_unmap(uint32_t virt_addr, uint32_t size)
{
    return (Mm_MmuUnmap((uint64_t)virt_addr, (uint64_t)size) == 0)
               ? E_OK : E_NOT_OK;
}
#endif /* OSEE_HAS_MMU */

#if (defined(OSEE_HAS_SMMU))
#include "Mm_Smmu.h"

int32_t osEE_smmu_init(uintptr_t base, void *pool, uint32_t pool_bytes)
{
    return Mm_SmmuInit(base, pool, (size_t)pool_bytes);
}

Std_ReturnType osEE_smmu_map(uint8_t sid, uint32_t iova, uint32_t phys_addr,
                             uint32_t size, uint32_t attr)
{
    return (Mm_SmmuMap((uint32_t)sid, (uint64_t)iova, (uint64_t)phys_addr,
                       (uint64_t)size, attr) == 0)
               ? E_OK : E_NOT_OK;
}

Std_ReturnType osEE_smmu_unmap(uint8_t sid, uint32_t iova, uint32_t size)
{
    return (Mm_SmmuUnmap((uint32_t)sid, (uint64_t)iova, (uint64_t)size) == 0)
               ? E_OK : E_NOT_OK;
}
#endif /* OSEE_HAS_SMMU */
