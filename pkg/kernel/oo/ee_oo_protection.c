/**
 * @file    ee_oo_protection.c
 * @brief   OS-Application model, ACL, trusted functions, peripheral access,
 *          protection error aggregation and ProtectionHook implementation.
 */

#include "ee_internal.h"
#include "ee_oo_protection.h"

#undef osEE_ar_call_protection_error

#if (defined(OSEE_HAS_SCHEDULE_TABLES))
#include "ee_oo_schedule_table.h"
#endif /* OSEE_HAS_SCHEDULE_TABLES */

#if (defined(OSEE_HAS_BSW_HOOKS))
extern uint8_t Scm_IsInitialized(void);
extern uint8_t Scm_ReportProtectionError(uint32_t errorCode,
                                         uint32_t errorParam);
#endif /* OSEE_HAS_BSW_HOOKS */

#if (defined(OSEE_HAS_ARTI))
#include "ee_oo_trace.h"
#endif /* OSEE_HAS_ARTI */

#if (defined(OSEE_HAS_DFX))
#include "ee_std_dfx.h"
#endif /* OSEE_HAS_DFX */

#if (defined(OSEE_HAS_PROTECTION_API))

#ifndef OSEE_ACL_OBJECT_NUMBER
#define OSEE_ACL_OBJECT_NUMBER      64U
#endif
#ifndef OSEE_PRIO_CAP_MAX_DEPTH
#define OSEE_PRIO_CAP_MAX_DEPTH     16U
#endif
#ifndef OSEE_PRIO_CAP_CORES
#define OSEE_PRIO_CAP_CORES         4U
#endif
#ifndef OSEE_SCHEDULE_TABLE_NUMBER
#define OSEE_SCHEDULE_TABLE_NUMBER  2U
#endif

#if defined(__GNUC__)
#define OSEE_PROT_WEAK  __attribute__((weak))
#else
#define OSEE_PROT_WEAK
#endif

/*==============================================================================
 * Static application descriptors and runtime control blocks
 *============================================================================*/

#define OSEE_DEFAULT_APP(APP_ID, TRUSTED, PROT, ASIL, ACCESS) \
    { \
        .app_id = (APP_ID), \
        .is_trusted = (TRUSTED), \
        .is_memory_protected = (PROT), \
        .app_asil = (ASIL), \
        .core_id = (CoreIdType)0U, \
        .app_prio = (OsEE_prio)0U, \
        .access_mask = (ACCESS), \
        .restart_task = INVALID_TASK \
    }

OSEE_PROT_WEAK const OsEE_AppDB osEE_app_db[OS_APP_MAX_NUM] = {
    OSEE_DEFAULT_APP(0U, OSEE_TRUE, OSEE_FALSE, 0U, OSEE_ACCESS_GLOBAL),
    OSEE_DEFAULT_APP(1U, OSEE_FALSE, OSEE_TRUE, 1U,
                     OSEE_ACCESS_READ | OSEE_ACCESS_WRITE),
    OSEE_DEFAULT_APP(2U, OSEE_FALSE, OSEE_TRUE, 2U, OSEE_ACCESS_READ),
    OSEE_DEFAULT_APP(3U, OSEE_FALSE, OSEE_FALSE, 3U,
                     OSEE_ACCESS_READ | OSEE_ACCESS_EXEC),
    OSEE_DEFAULT_APP(4U, OSEE_FALSE, OSEE_FALSE, 4U, OSEE_ACCESS_NONE),
    OSEE_DEFAULT_APP(5U, OSEE_FALSE, OSEE_FALSE, 4U, OSEE_ACCESS_NONE),
    OSEE_DEFAULT_APP(6U, OSEE_FALSE, OSEE_FALSE, 4U, OSEE_ACCESS_NONE),
    OSEE_DEFAULT_APP(7U, OSEE_FALSE, OSEE_FALSE, 4U, OSEE_ACCESS_NONE)
};

OsEE_AppCB osEE_app_cb[OS_APP_MAX_NUM];
static const OsEE_AppDB *osEE_app_db_runtime[OS_APP_MAX_NUM];
static OsEE_App osEE_app_runtime[OS_APP_MAX_NUM];
static ApplicationType osEE_current_app = OS_APP_KERNEL_ID;
static boolean osEE_current_app_explicit = FALSE;
static StatusType osEE_last_protection_error = E_OK;
static uint32_t osEE_last_protection_param1 = 0U;
static uint32_t osEE_last_protection_param2 = 0U;
static boolean osEE_in_protection_hook = FALSE;
static boolean osEE_in_user_hook = FALSE;
static boolean osEE_protection_initialized = FALSE;
static boolean osEE_app_startup_done = FALSE;
static OsEE_ProtectionHookType osEE_registered_protection_hook;
static OsEE_ApplicationHookType
    osEE_registered_app_hook[OS_APP_MAX_NUM];
static OsEE_UserHookType osEE_registered_user_hook;

typedef struct OsEE_AclSlot_tag {
    boolean                used;
    ObjectIDType           object_id;
    OsEE_ObjectAccessType  access;
} OsEE_AclSlot;

static OsEE_AclSlot osEE_acl_slots[OSEE_ACL_OBJECT_NUMBER];

#if (defined(OSEE_HAS_SCHEDULE_TABLES))
static ApplicationType
    osEE_st_owner[OSEE_SCHEDULE_TABLE_NUMBER];
#endif

#if defined(OSEE_HAS_TRUSTED_FUNCTION)
static OsEE_TrustedFunctionType
    osEE_trusted_funcs[OSEE_TRUSTED_FUNCTION_NUMBER];
#endif /* OSEE_HAS_TRUSTED_FUNCTION */

typedef struct OsEE_PrioCapEntry_tag {
    OsEE_TDB  *p_tdb;
    TaskPrio   old_prio;
} OsEE_PrioCapEntry;

static OsEE_PrioCapEntry
    osEE_prio_cap_stack[OSEE_PRIO_CAP_CORES][OSEE_PRIO_CAP_MAX_DEPTH];
static uint8_t osEE_prio_cap_depth[OSEE_PRIO_CAP_CORES];

/*==============================================================================
 * Weak HAL / BSW defaults
 *============================================================================*/

OSEE_PROT_WEAK void osEE_hal_mp_setup_app_ranges(ApplicationType app_id,
                                                 OsEE_bool enable)
{
    (void)app_id;
    (void)enable;
}

OSEE_PROT_WEAK void osEE_hal_mp_disable_app_isr2(ApplicationType app_id,
                                                 OsEE_bool disable)
{
    (void)app_id;
    (void)disable;
}

OSEE_PROT_WEAK void osEE_hal_mp_app_terminated(ApplicationType app_id)
{
    (void)app_id;
}

OSEE_PROT_WEAK ProtectionHookReturnType ProtectionHook(StatusType error)
{
    (void)error;
    return OSEE_PROTECTION_SHUTDOWN;
}

OSEE_PROT_WEAK void osEE_protection_hal_dem_report(StatusType error)
{
    (void)error;
}

OSEE_PROT_WEAK void osEE_protection_hal_dlt_report(StatusType error,
                                                   uint32_t param1,
                                                   uint32_t param2)
{
    (void)param2;
#if (defined(OSEE_HAS_BSW_HOOKS))
    if (Scm_IsInitialized() != 0U) {
        (void)Scm_ReportProtectionError((uint32_t)error, param1);
    }
#else
    (void)error;
    (void)param1;
#endif
}

OSEE_PROT_WEAK void osEE_hal_mp_run_task_func(P2FUNC(void, TYPEDEF, f)(void))
{
    if (f != NULL) {
        f();
    }
}

/*==============================================================================
 * Internal helpers
 *============================================================================*/

static OsEE_CDB *osEE_prot_get_cdb(void)
{
    return osEE_get_curr_core();
}

static OsEE_CCB *osEE_prot_get_ccb(void)
{
    OsEE_CDB *p_cdb = osEE_prot_get_cdb();

    return ((p_cdb != NULL) && (p_cdb->p_ccb != NULL))
               ? p_cdb->p_ccb : NULL;
}

static OsEE_CDB *osEE_prot_get_ccb_cdb(void)
{
    return osEE_prot_get_cdb();
}

static OsEE_AppCB *osEE_app_cb_valid(ApplicationType app_id)
{
    if (app_id >= (ApplicationType)OS_APP_MAX_NUM) {
        return NULL;
    }
    return &osEE_app_cb[app_id];
}

static const OsEE_AppDB *osEE_app_db_valid(ApplicationType app_id)
{
    if (app_id >= (ApplicationType)OS_APP_MAX_NUM) {
        return NULL;
    }
    if (osEE_app_db_runtime[app_id] != NULL) {
        return osEE_app_db_runtime[app_id];
    }
    return &osEE_app_db[app_id];
}

static OsEE_TDB *osEE_find_tdb(TaskType tid)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();

    if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL) ||
        (tid >= (TaskType)p_kdb->tdb_array_size)) {
        return NULL;
    }
    return (*p_kdb->p_tdb_ptr_array)[tid];
}

static boolean osEE_app_table_contains(const TaskType *p_table, uint8_t num,
                                       TaskType tid)
{
    uint8_t i;

    if (p_table == NULL) {
        return FALSE;
    }
    for (i = 0U; i < num; ++i) {
        if (p_table[i] == tid) {
            return TRUE;
        }
    }
    return FALSE;
}

static boolean osEE_app_isr_table_contains(const IsrType *p_table, uint8_t num,
                                           ISRType id)
{
    uint8_t i;

    if (p_table == NULL) {
        return FALSE;
    }
    for (i = 0U; i < num; ++i) {
        if (p_table[i] == id) {
            return TRUE;
        }
    }
    return FALSE;
}

static ApplicationType osEE_tdb_app_id(const OsEE_TDB *p_tdb)
{
    ApplicationType app;

    if (p_tdb == NULL) {
        return INVALID_APPLICATION;
    }
    for (app = 0U; app < (ApplicationType)OS_APP_MAX_NUM; ++app) {
        const OsEE_AppDB *p_db = osEE_app_db_runtime[app];

        if (p_db == NULL) {
            continue;
        }
        if (osEE_app_table_contains(p_db->p_task_table, p_db->task_num,
                                    p_tdb->tid)) {
            return app;
        }
        if (osEE_app_isr_table_contains(p_db->p_isr2_table, p_db->isr2_num,
                                        (ISRType)p_tdb->tid)) {
            return app;
        }
    }
#if (defined(OSEE_HAS_OS_APPLICATIONS))
    if (p_tdb->app_id < (uint8_t)OS_APP_MAX_NUM) {
        return (ApplicationType)p_tdb->app_id;
    }
#endif /* OSEE_HAS_OS_APPLICATIONS */
    if (osEE_app_db_runtime[0] != NULL) {
        return OS_APP_KERNEL_ID;
    }
    return INVALID_APPLICATION;
}

static boolean osEE_app_is_privileged(ApplicationType app_id)
{
    const OsEE_AppDB *p_db = osEE_app_db_valid(app_id);

    if (p_db == NULL) {
        return FALSE;
    }
    return ((p_db->is_trusted != FALSE) ||
            ((p_db->access_mask & OSEE_ACCESS_GLOBAL) != 0UL))
               ? TRUE : FALSE;
}

static void osEE_release_task_mutexes(OsEE_TDB *p_tdb)
{
#if (defined(OSEE_HAS_MUTEX))
    OsEE_TCB *p_tcb;

    if ((p_tdb == NULL) || (p_tdb->p_tcb == NULL)) {
        return;
    }
    p_tcb = p_tdb->p_tcb;
    while (p_tcb->p_first_mtx != NULL) {
        OsEE_MDB *p_mdb = p_tcb->p_first_mtx;
        OsEE_MCB *p_mcb = p_mdb->p_mcb;

        if (p_mcb == NULL) {
            p_tcb->p_first_mtx = NULL;
            break;
        }
        p_tcb->p_first_mtx = p_mcb->p_next;
        p_mcb->p_next = NULL;
        p_mcb->prev_prio = 0U;
#if (defined(OSEE_HAS_CHECKS))
        p_mcb->locked = OSEE_FALSE;
#endif /* OSEE_HAS_CHECKS */
#if (!defined(OSEE_SINGLECORE))
        if (p_mdb->mtx_type == OSEE_MUTEX_SPINLOCK) {
            if (p_mdb->p_lock != NULL) {
                osEE_hal_spin_unlock(p_mdb->p_lock);
            }
        }
        if (p_mcb->mtx_owner == (TaskType)p_tdb->tid) {
            p_mcb->mtx_owner = INVALID_TASK;
        }
#endif /* !OSEE_SINGLECORE */
    }
#else
    (void)p_tdb;
#endif /* OSEE_HAS_MUTEX */
}

static void osEE_app_cleanup_task_cb(OsEE_TDB *p_tdb)
{
    OsEE_TCB *p_tcb;

    if ((p_tdb == NULL) || (p_tdb->p_tcb == NULL)) {
        return;
    }
    p_tcb = p_tdb->p_tcb;
    osEE_release_task_mutexes(p_tdb);
    p_tcb->current_num_of_act = 0U;
    p_tcb->status = OSEE_TASK_SUSPENDED;
    p_tcb->current_prio = p_tdb->ready_prio;
#if (defined(OSEE_HAS_EVENTS))
    p_tcb->event_mask = 0U;
    p_tcb->wait_mask = 0U;
#endif /* OSEE_HAS_EVENTS */
}

/*==============================================================================
 * ACL implementation
 *============================================================================*/

void osEE_acl_reset(void)
{
    uint16_t i;

    for (i = 0U; i < (uint16_t)OSEE_ACL_OBJECT_NUMBER; ++i) {
        osEE_acl_slots[i].used = FALSE;
        osEE_acl_slots[i].object_id = INVALID_OBJECT_ID;
        osEE_acl_slots[i].access.object_type = OSEE_OBJECT_TASK;
        osEE_acl_slots[i].access.object_index = 0U;
        osEE_acl_slots[i].access.owner_app_id = INVALID_APPLICATION;
    }
}

static OsEE_AclSlot *osEE_acl_find(ObjectIDType object_id)
{
    uint16_t i;

    for (i = 0U; i < (uint16_t)OSEE_ACL_OBJECT_NUMBER; ++i) {
        if ((osEE_acl_slots[i].used != FALSE) &&
            (osEE_acl_slots[i].object_id == object_id)) {
            return &osEE_acl_slots[i];
        }
    }
    return NULL;
}

static OsEE_AclSlot *osEE_acl_alloc(ObjectIDType object_id)
{
    uint16_t i;

    for (i = 0U; i < (uint16_t)OSEE_ACL_OBJECT_NUMBER; ++i) {
        if (osEE_acl_slots[i].used == FALSE) {
            osEE_acl_slots[i].used = TRUE;
            osEE_acl_slots[i].object_id = object_id;
            return &osEE_acl_slots[i];
        }
    }
    return NULL;
}

static void osEE_acl_set_default_task(ObjectIDType object_id,
                                      OsEE_ObjectType type,
                                      ApplicationType owner)
{
    OsEE_AclSlot *p_slot = osEE_acl_find(object_id);
    uint32_t owner_bit;
    uint8_t i;

    if (p_slot == NULL) {
        p_slot = osEE_acl_alloc(object_id);
    }
    if (p_slot == NULL) {
        return;
    }
    p_slot->access.object_type = type;
    p_slot->access.object_index = (uint16_t)object_id;
    p_slot->access.owner_app_id = owner;
    owner_bit = (owner < (ApplicationType)32U)
                    ? ((uint32_t)1UL << owner) : 0UL;
    for (i = 0U; i < (uint8_t)OSEE_ACCESS_TYPE_NUM; ++i) {
        p_slot->access.access_mask[i] = owner_bit;
    }
}

static void osEE_acl_rebuild_from_apps(void)
{
    ApplicationType app;

    osEE_acl_reset();
    for (app = 0U; app < (ApplicationType)OS_APP_MAX_NUM; ++app) {
        const OsEE_AppDB *p_db = osEE_app_db_valid(app);
        uint8_t i;

        if (p_db == NULL) {
            continue;
        }
        if (p_db->p_task_table != NULL) {
            for (i = 0U; i < p_db->task_num; ++i) {
                TaskType tid = p_db->p_task_table[i];
                OsEE_TDB *p_tdb = osEE_find_tdb(tid);

                if (tid == INVALID_TASK) {
                    continue;
                }
                osEE_acl_set_default_task(
                    OSEE_OBJECT_ID_TASK(tid),
                    ((p_tdb != NULL) &&
                     (p_tdb->task_type == OSEE_TASK_TYPE_ISR2))
                        ? OSEE_OBJECT_ISR : OSEE_OBJECT_TASK,
                    app);
            }
        }
        if (p_db->p_isr2_table != NULL) {
            for (i = 0U; i < p_db->isr2_num; ++i) {
                IsrType isr = p_db->p_isr2_table[i];

                if (isr != INVALID_ISR) {
                    osEE_acl_set_default_task(OSEE_OBJECT_ID_ISR(isr),
                                              OSEE_OBJECT_ISR, app);
                }
            }
        }
    }
    /* Also register configured TDB ownership for direct app_id fields. */
    {
        OsEE_KDB *p_kdb = osEE_get_kernel();
        MemSize i;

        if ((p_kdb != NULL) && (p_kdb->p_tdb_ptr_array != NULL)) {
            for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
                OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];
                ApplicationType owner;

                if (p_tdb == NULL) {
                    continue;
                }
                owner = osEE_tdb_app_id(p_tdb);
                if (owner >= (ApplicationType)OS_APP_MAX_NUM) {
                    continue;
                }
                if (p_tdb->task_type == OSEE_TASK_TYPE_IDLE) {
                    continue;
                }
                if (osEE_acl_find((ObjectIDType)p_tdb->tid) == NULL) {
                    osEE_acl_set_default_task(
                        (ObjectIDType)p_tdb->tid,
                        (p_tdb->task_type == OSEE_TASK_TYPE_ISR2)
                            ? OSEE_OBJECT_ISR : OSEE_OBJECT_TASK,
                        owner);
                }
            }
        }
    }
}

StatusType osEE_acl_register_object(ObjectIDType object_id,
                                    const OsEE_ObjectAccessType *p_access)
{
    OsEE_AclSlot *p_slot;
    uint8_t i;

    if ((p_access == NULL) || (object_id == INVALID_OBJECT_ID) ||
        (p_access->object_type > OSEE_OBJECT_MEMORY) ||
        ((p_access->owner_app_id != INVALID_APPLICATION) &&
         (p_access->owner_app_id >= (ApplicationType)OS_APP_MAX_NUM))) {
        return E_OS_ID;
    }
    p_slot = osEE_acl_find(object_id);
    if (p_slot == NULL) {
        p_slot = osEE_acl_alloc(object_id);
        if (p_slot == NULL) {
            return E_OS_LIMIT;
        }
    }
    p_slot->access = *p_access;
    for (i = 0U; i < (uint8_t)OSEE_ACCESS_TYPE_NUM; ++i) {
        p_slot->access.access_mask[i] &= (uint32_t)0xFFFFFFFFUL;
    }
    p_slot->used = TRUE;
    p_slot->object_id = object_id;
    return E_OK;
}

const OsEE_ObjectAccessType *osEE_acl_get_object(ObjectIDType object_id)
{
    OsEE_AclSlot *p_slot = osEE_acl_find(object_id);

    return (p_slot != NULL) ? &p_slot->access : NULL;
}

StatusType osEE_acl_set_object_access(ObjectIDType object_id,
                                      AccessType access,
                                      uint32_t app_mask)
{
    OsEE_AclSlot *p_slot = osEE_acl_find(object_id);

    if (p_slot == NULL) {
        return E_OS_ID;
    }
    if ((access & OSEE_ACCESS_READ) != 0UL) {
        p_slot->access.access_mask[OSEE_ACCESS_TYPE_READ] = app_mask;
    }
    if ((access & OSEE_ACCESS_WRITE) != 0UL) {
        p_slot->access.access_mask[OSEE_ACCESS_TYPE_WRITE] = app_mask;
    }
    if ((access & OSEE_ACCESS_EXEC) != 0UL) {
        p_slot->access.access_mask[OSEE_ACCESS_TYPE_EXEC] = app_mask;
    }
    if ((access & OSEE_ACCESS_STACK) != 0UL) {
        p_slot->access.access_mask[OSEE_ACCESS_TYPE_STACK] = app_mask;
    }
    return E_OK;
}

StatusType osEE_acl_set_object_owner(ObjectIDType object_id,
                                     ApplicationType owner_app_id)
{
    OsEE_AclSlot *p_slot = osEE_acl_find(object_id);

    if ((p_slot == NULL) ||
        ((owner_app_id != INVALID_APPLICATION) &&
         (owner_app_id >= (ApplicationType)OS_APP_MAX_NUM))) {
        return E_OS_ID;
    }
    p_slot->access.owner_app_id = owner_app_id;
    return E_OK;
}

OsEE_bool osEE_check_object_access(ApplicationType app_id,
                                   ObjectIDType object_id,
                                   AccessType access)
{
    OsEE_AclSlot *p_slot;
    const OsEE_AppDB *p_db;
    uint32_t app_bit;

    if ((app_id >= (ApplicationType)OS_APP_MAX_NUM) ||
        (object_id == INVALID_OBJECT_ID)) {
        return FALSE;
    }
    p_db = osEE_app_db_valid(app_id);
    if (p_db == NULL) {
        return FALSE;
    }
    if (osEE_app_is_privileged(app_id) == TRUE) {
        return TRUE;
    }
    if ((access & OSEE_ACCESS_GLOBAL) != 0UL) {
        return FALSE;
    }
    app_bit = (uint32_t)1UL << app_id;
    p_slot = osEE_acl_find(object_id);
    if (p_slot != NULL) {
        if ((access & OSEE_ACCESS_READ) != 0UL) {
            if ((p_slot->access.access_mask[OSEE_ACCESS_TYPE_READ] &
                 app_bit) == 0UL) {
                return FALSE;
            }
        }
        if ((access & OSEE_ACCESS_WRITE) != 0UL) {
            if ((p_slot->access.access_mask[OSEE_ACCESS_TYPE_WRITE] &
                 app_bit) == 0UL) {
                return FALSE;
            }
        }
        if ((access & OSEE_ACCESS_EXEC) != 0UL) {
            if ((p_slot->access.access_mask[OSEE_ACCESS_TYPE_EXEC] &
                 app_bit) == 0UL) {
                return FALSE;
            }
        }
        if ((access & OSEE_ACCESS_STACK) != 0UL) {
            if ((p_slot->access.access_mask[OSEE_ACCESS_TYPE_STACK] &
                 app_bit) == 0UL) {
                return FALSE;
            }
        }
        return TRUE;
    }
    if (object_id < (ObjectIDType)0x1000UL) {
        OsEE_TDB *p_tdb = osEE_find_tdb((TaskType)object_id);

        if (p_tdb != NULL) {
            ApplicationType owner = osEE_tdb_app_id(p_tdb);

            return (owner == app_id) ? TRUE : FALSE;
        }
    }
    /* Unconfigured non-task object: preserve legacy capability check. */
    return ((p_db->access_mask & access) == access) ? TRUE : FALSE;
}

OsEE_bool osEE_check_object_ownership(ApplicationType app_id,
                                      ObjectIDType object_id)
{
    OsEE_AclSlot *p_slot;

    if ((app_id >= (ApplicationType)OS_APP_MAX_NUM) ||
        (object_id == INVALID_OBJECT_ID)) {
        return FALSE;
    }
    p_slot = osEE_acl_find(object_id);
    if (p_slot != NULL) {
        if (p_slot->access.owner_app_id == INVALID_APPLICATION) {
            return FALSE;
        }
        return (p_slot->access.owner_app_id == app_id) ? TRUE : FALSE;
    }
    if (object_id < (ObjectIDType)0x1000UL) {
        OsEE_TDB *p_tdb = osEE_find_tdb((TaskType)object_id);

        if (p_tdb != NULL) {
            return (osEE_tdb_app_id(p_tdb) == app_id) ? TRUE : FALSE;
        }
    }
    if (osEE_app_is_privileged(app_id) == TRUE) {
        return TRUE;
    }
    if (app_id < (ApplicationType)32U) {
        return ((((OsEE_AccessMask)object_id) &
                 ((OsEE_AccessMask)1UL << app_id)) != 0UL) ? TRUE : FALSE;
    }
    return FALSE;
}

OsEE_bool osEE_check_object_access_by_type(OsEE_ObjectType type,
                                           uint16_t object_index,
                                           ApplicationType app_id,
                                           AccessType access)
{
    ObjectIDType object_id;

    switch (type) {
    case OSEE_OBJECT_TASK:
        object_id = OSEE_OBJECT_ID_TASK(object_index);
        break;
    case OSEE_OBJECT_ISR:
        object_id = OSEE_OBJECT_ID_ISR(object_index);
        break;
    case OSEE_OBJECT_RESOURCE:
        object_id = OSEE_OBJECT_ID_RESOURCE(object_index);
        break;
    case OSEE_OBJECT_COUNTER:
        object_id = OSEE_OBJECT_ID_COUNTER(object_index);
        break;
    case OSEE_OBJECT_ALARM:
        object_id = OSEE_OBJECT_ID_ALARM(object_index);
        break;
    case OSEE_OBJECT_SCHEDULE_TABLE:
        object_id = OSEE_OBJECT_ID_SCHEDULE_TABLE(object_index);
        break;
    case OSEE_OBJECT_PERIPHERAL:
        object_id = OSEE_OBJECT_ID_PERIPHERAL(object_index);
        break;
    case OSEE_OBJECT_MEMORY:
        object_id = OSEE_OBJECT_ID_MEMORY(object_index);
        break;
    default:
        return FALSE;
    }
    return osEE_check_object_access(app_id, object_id, access);
}

/*==============================================================================
 * Application lifecycle
 *============================================================================*/

#if (defined(OSEE_HAS_SCHEDULE_TABLES))
void osEE_acl_register_schedule_owner(ApplicationType app_id,
                                      ScheduleTableType table_id)
{
    if ((app_id < (ApplicationType)OS_APP_MAX_NUM) &&
        (table_id < (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER)) {
        osEE_st_owner[table_id] = app_id;
    }
}
#endif /* OSEE_HAS_SCHEDULE_TABLES */

void osEE_app_terminate_all_tasks(ApplicationType app_id)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    MemSize i;

    if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL)) {
        return;
    }
    for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
        OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];

        if ((p_tdb == NULL) ||
            (p_tdb->task_type == OSEE_TASK_TYPE_IDLE) ||
            (p_tdb->task_type == OSEE_TASK_TYPE_ISR2)) {
            continue;
        }
        if (osEE_tdb_app_id(p_tdb) != app_id) {
            continue;
        }
        osEE_app_cleanup_task_cb(p_tdb);
    }
}

void osEE_app_disable_all_isr2(ApplicationType app_id)
{
    OsEE_KDB *p_kdb = osEE_get_kernel();
    OsEE_bool found = OSEE_FALSE;
    MemSize i;

    if ((p_kdb == NULL) || (p_kdb->p_tdb_ptr_array == NULL)) {
        osEE_hal_mp_disable_app_isr2(app_id, OSEE_TRUE);
        return;
    }
    for (i = 0U; i < p_kdb->tdb_array_size; ++i) {
        OsEE_TDB *p_tdb = (*p_kdb->p_tdb_ptr_array)[i];

        if ((p_tdb == NULL) || (p_tdb->task_type != OSEE_TASK_TYPE_ISR2)) {
            continue;
        }
        if (osEE_tdb_app_id(p_tdb) != app_id) {
            continue;
        }
        found = OSEE_TRUE;
        osEE_app_cleanup_task_cb(p_tdb);
    }
    (void)found;
    osEE_hal_mp_disable_app_isr2(app_id, OSEE_TRUE);
}

static boolean osEE_alarm_belongs_to_app(const OsEE_AlarmDB *p_alarm,
                                         ApplicationType app_id)
{
    if (p_alarm == NULL) {
        return FALSE;
    }
#if (defined(OSEE_HAS_ALARMS))
    {
        const OsEE_TriggerDB *p_trigger = osEE_alarm_get_trigger_db(
            (OsEE_AlarmDB *)p_alarm);
        const OsEE_action *p_action = &p_alarm->action;

        if (p_trigger != NULL) {
#if (defined(OSEE_HAS_OS_APPLICATIONS))
            if ((p_trigger->owner_app_id != OSEE_UNASSIGNED_APP_ID) &&
                ((ApplicationType)p_trigger->owner_app_id <
                 (ApplicationType)OS_APP_MAX_NUM)) {
                if ((ApplicationType)p_trigger->owner_app_id == app_id) {
                    return TRUE;
                }
            }
#endif /* OSEE_HAS_OS_APPLICATIONS */
        }
        if ((p_action->type == OSEE_ACTION_TASK) ||
            (p_action->type == OSEE_ACTION_EVENT)) {
            if ((p_action->param.p_tdb != NULL) &&
                (osEE_tdb_app_id(p_action->param.p_tdb) == app_id)) {
                return TRUE;
            }
        }
    }
#else
    (void)app_id;
#endif /* OSEE_HAS_ALARMS */
    return FALSE;
}

void osEE_app_cleanup_timers(ApplicationType app_id)
{
#if (defined(OSEE_HAS_COUNTERS)) && (defined(OSEE_HAS_ALARMS))
    OsEE_KDB *p_kdb = osEE_get_kernel();
    MemSize i;

    if ((p_kdb != NULL) && (p_kdb->p_alarm_ptr_array != NULL)) {
        for (i = 0U; i < p_kdb->alarm_array_size; ++i) {
            OsEE_AlarmDB *p_alarm = (*p_kdb->p_alarm_ptr_array)[i];
            OsEE_TriggerDB *p_trigger;
            OsEE_TriggerCB *p_trigger_cb;

            if ((p_alarm == NULL) ||
                (osEE_alarm_belongs_to_app(p_alarm, app_id) == FALSE)) {
                continue;
            }
            p_trigger = osEE_alarm_get_trigger_db(p_alarm);
            if ((p_trigger == NULL) || (p_trigger->p_trigger_cb == NULL)) {
                continue;
            }
            p_trigger_cb = p_trigger->p_trigger_cb;
            if (p_trigger_cb->active != OSEE_FALSE) {
                (void)osEE_alarm_cancel(p_alarm);
            }
        }
    }
    if ((p_kdb != NULL) && (p_kdb->p_counter_ptr_array != NULL)) {
        for (i = 0U; i < p_kdb->counter_array_size; ++i) {
            OsEE_CounterDB *p_counter = (*p_kdb->p_counter_ptr_array)[i];

            if (p_counter == NULL) {
                continue;
            }
#if (defined(OSEE_HAS_OS_APPLICATIONS))
            if ((p_counter->owner_app_id != OSEE_UNASSIGNED_APP_ID) &&
                ((ApplicationType)p_counter->owner_app_id == app_id)) {
                if (p_counter->p_counter_cb != NULL) {
                    p_counter->p_counter_cb->value = 0U;
                    p_counter->p_counter_cb->trigger_queue = NULL;
                }
            }
#else
            (void)app_id;
            (void)p_counter;
#endif /* OSEE_HAS_OS_APPLICATIONS */
        }
    }
#else
    (void)app_id;
#endif /* OSEE_HAS_COUNTERS && OSEE_HAS_ALARMS */

#if (defined(OSEE_HAS_SCHEDULE_TABLES))
    {
        ScheduleTableType table;

        for (table = 0U;
             table < (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER; ++table) {
            ScheduleTableStatusType status = SCHEDULETABLE_STOPPED;

            if (osEE_st_owner[table] != app_id) {
                continue;
            }
            if (osEE_get_schedule_table_status(table, &status) == E_OK) {
                if (status != SCHEDULETABLE_STOPPED) {
                    (void)osEE_stop_schedule_table(table);
                }
            }
        }
    }
#endif /* OSEE_HAS_SCHEDULE_TABLES */
}

static void osEE_app_cb_init_internal(ApplicationType app_id)
{
    OsEE_AppCB *p_cb = &osEE_app_cb[app_id];
    const OsEE_AppDB *p_db = osEE_app_db_valid(app_id);

    p_cb->app_state = APP_STATE_ACCESSIBLE;
    p_cb->trusted_func_calls_counter = 0U;
    p_cb->is_tp_delayed = FALSE;
    p_cb->activate_cnt = 0U;
    p_cb->p_app_db = p_db;
    p_cb->isr2_disable_nesting = 0U;
    p_cb->restart_task_active = FALSE;
    osEE_app_runtime[app_id].p_db = p_db;
    osEE_app_runtime[app_id].p_cb = p_cb;
    osEE_app_runtime[app_id].app_id = app_id;
}

void osEE_protection_init(void)
{
    ApplicationType app;
#if defined(OSEE_HAS_TRUSTED_FUNCTION)
    TrustedFunctionIndexType i;
#endif /* OSEE_HAS_TRUSTED_FUNCTION */

    for (app = 0U; app < (ApplicationType)OS_APP_MAX_NUM; ++app) {
        osEE_app_db_runtime[app] = &osEE_app_db[app];
        osEE_app_cb_init_internal(app);
        osEE_registered_app_hook[app] = NULL;
    }
#if defined(OSEE_HAS_TRUSTED_FUNCTION)
    for (i = 0U; i < (TrustedFunctionIndexType)OSEE_TRUSTED_FUNCTION_NUMBER;
         ++i) {
        osEE_trusted_funcs[i].owner = INVALID_APPLICATION;
        osEE_trusted_funcs[i].func_id = (uint32_t)i;
        osEE_trusted_funcs[i].func = NULL;
        osEE_trusted_funcs[i].used = OSEE_FALSE;
        osEE_trusted_funcs[i].param_check = OSEE_FALSE;
    }
#endif /* OSEE_HAS_TRUSTED_FUNCTION */
#if (defined(OSEE_HAS_SCHEDULE_TABLES))
    {
        ScheduleTableType table;

        for (table = 0U;
             table < (ScheduleTableType)OSEE_SCHEDULE_TABLE_NUMBER; ++table) {
            osEE_st_owner[table] = OS_APP_KERNEL_ID;
        }
    }
#endif /* OSEE_HAS_SCHEDULE_TABLES */
    osEE_acl_reset();
    osEE_acl_rebuild_from_apps();
    osEE_current_app = OS_APP_KERNEL_ID;
    osEE_current_app_explicit = FALSE;
    osEE_last_protection_error = E_OK;
    osEE_last_protection_param1 = 0U;
    osEE_last_protection_param2 = 0U;
    osEE_in_protection_hook = FALSE;
    osEE_in_user_hook = FALSE;
    osEE_registered_protection_hook = NULL;
    osEE_registered_user_hook = NULL;
    osEE_protection_initialized = TRUE;
    osEE_app_startup_done = FALSE;
    osEE_scheduler_reset_prio_cap();
}

StatusType osEE_app_register(ApplicationType app_id,
                             const OsEE_AppDB *p_app_db)
{
    if ((app_id >= (ApplicationType)OS_APP_MAX_NUM) ||
        (p_app_db == NULL)) {
        return E_OS_ID;
    }
    osEE_app_db_runtime[app_id] = p_app_db;
    osEE_app_cb_init_internal(app_id);
    osEE_acl_rebuild_from_apps();
    return E_OK;
}

const OsEE_AppDB *osEE_app_get_db(ApplicationType app_id)
{
    return osEE_app_db_valid(app_id);
}

OsEE_AppCB *osEE_app_get_cb(ApplicationType app_id)
{
    return osEE_app_cb_valid(app_id);
}

void osEE_app_startup_all(void)
{
    ApplicationType app;

    if ((osEE_app_startup_done != FALSE) ||
        (osEE_protection_initialized == FALSE)) {
        return;
    }
    osEE_app_startup_done = TRUE;
    for (app = 0U; app < (ApplicationType)OS_APP_MAX_NUM; ++app) {
        const OsEE_AppDB *p_db = osEE_app_db_valid(app);

        if ((p_db != NULL) && (p_db->p_startup_hook != NULL) &&
            (osEE_app_cb[app].app_state == APP_STATE_ACCESSIBLE)) {
            p_db->p_startup_hook();
        }
    }
}

void osEE_app_shutdown_all(StatusType error)
{
    ApplicationType app;

    for (app = 0U; app < (ApplicationType)OS_APP_MAX_NUM; ++app) {
        const OsEE_AppDB *p_db = osEE_app_db_valid(app);

        if ((p_db != NULL) && (p_db->p_shutdown_hook != NULL)) {
            p_db->p_shutdown_hook(error);
        }
        osEE_app_cb[app].app_state = APP_STATE_TERMINATED;
        osEE_app_cb[app].trusted_func_calls_counter = 0U;
        osEE_hal_mp_setup_app_ranges(app, OSEE_FALSE);
        osEE_hal_mp_app_terminated(app);
    }
}

void osEE_call_application_hook(ApplicationType app, StatusType error)
{
    const OsEE_AppDB *p_db;

    if (app >= (ApplicationType)OS_APP_MAX_NUM) {
        return;
    }
    if (osEE_registered_app_hook[app] != NULL) {
        osEE_registered_app_hook[app](app, error);
        return;
    }
    p_db = osEE_app_db_valid(app);
    if ((p_db != NULL) && (p_db->p_error_hook != NULL)) {
        p_db->p_error_hook(error);
    }
}

void osEE_call_user_hook(StatusType error)
{
    if ((osEE_registered_user_hook == NULL) ||
        (osEE_in_user_hook != FALSE)) {
        return;
    }
    osEE_in_user_hook = TRUE;
    osEE_registered_user_hook(error);
    osEE_in_user_hook = FALSE;
}

static OsEE_AppState osEE_app_state_valid(ApplicationType app_id)
{
    if (app_id >= (ApplicationType)OS_APP_MAX_NUM) {
        return APP_STATE_TERMINATED;
    }
    return osEE_app_cb[app_id].app_state;
}

OsEE_AppState osEE_get_application_state(ApplicationType app_id)
{
    return osEE_app_state_valid(app_id);
}

ApplicationStateType GetApplicationState(ApplicationType Application)
{
    return osEE_app_state_valid(Application);
}

static boolean osEE_app_is_kernel_ctx(void)
{
    OsEE_CDB *p_cdb = osEE_prot_get_cdb();
    OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;

    return ((p_ccb != NULL) && (p_ccb->p_curr_app == NULL) &&
            (p_ccb->p_curr == NULL)) ? TRUE : FALSE;
}

StatusType osEE_app_terminate(ApplicationType app_id)
{
    OsEE_AppCB *p_cb;
    const OsEE_AppDB *p_db;
    OsEE_CDB *p_cdb;
    OsEE_CCB *p_ccb;

    if (app_id >= (ApplicationType)OS_APP_MAX_NUM) {
        return E_OS_ID;
    }
    p_cb = &osEE_app_cb[app_id];
    p_db = osEE_app_db_valid(app_id);
    if (p_cb->app_state == APP_STATE_TERMINATED) {
        return E_OK;
    }
    p_cb->app_state = APP_STATE_TERMINATED;
    p_cb->trusted_func_calls_counter = 0U;
    p_cb->is_tp_delayed = FALSE;
    p_cb->isr2_disable_nesting = 0U;
    p_cb->restart_task_active = FALSE;

    osEE_app_terminate_all_tasks(app_id);
    osEE_app_disable_all_isr2(app_id);
    osEE_app_cleanup_timers(app_id);
    osEE_hal_mp_setup_app_ranges(app_id, OSEE_FALSE);

    p_cdb = osEE_prot_get_ccb_cdb();
    p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
    if ((p_ccb != NULL) && (p_ccb->p_curr_app == &osEE_app_runtime[app_id])) {
        OsEE_TDB *p_idle = (p_cdb != NULL) ? p_cdb->p_idle_task : NULL;

        p_ccb->p_curr_app = NULL;
        if ((p_idle != NULL) &&
            (p_ccb->p_curr != p_idle) &&
            (p_ccb->p_curr != NULL) &&
            (osEE_tdb_app_id(p_ccb->p_curr) == app_id)) {
            p_ccb->p_curr = p_idle;
        }
    }
    if ((p_db != NULL) && (p_db->p_shutdown_hook != NULL)) {
        p_db->p_shutdown_hook(E_OK);
    }
    osEE_hal_mp_app_terminated(app_id);
    return E_OK;
}

StatusType osEE_terminate_application(ApplicationType app_id)
{
    return osEE_app_terminate(app_id);
}

StatusType osEE_app_create_restart_task(ApplicationType app_id)
{
    const OsEE_AppDB *p_db = osEE_app_db_valid(app_id);
    OsEE_TDB *p_tdb;
    OsEE_AppCB *p_cb;

    if ((p_db == NULL) || (app_id >= (ApplicationType)OS_APP_MAX_NUM)) {
        return E_OS_ID;
    }
    p_cb = &osEE_app_cb[app_id];
    if (p_db->restart_task == INVALID_TASK) {
        p_cb->restart_task_active = FALSE;
        return E_OK;
    }
    p_tdb = osEE_find_tdb(p_db->restart_task);
    if ((p_tdb == NULL) || (p_tdb->p_tcb == NULL)) {
        return E_OS_ID;
    }
    p_tdb->p_tcb->current_num_of_act = 1U;
    p_tdb->p_tcb->status = OSEE_TASK_READY;
    p_tdb->p_tcb->current_prio = p_tdb->ready_prio;
    p_cb->restart_task_active = TRUE;
    return E_OK;
}

StatusType osEE_app_restart(ApplicationType app_id)
{
    OsEE_AppCB *p_cb;
    const OsEE_AppDB *p_db;

    if (app_id >= (ApplicationType)OS_APP_MAX_NUM) {
        return E_OS_ID;
    }
    p_cb = &osEE_app_cb[app_id];
    p_db = osEE_app_db_valid(app_id);

    (void)osEE_app_terminate(app_id);
    osEE_app_cb_init_internal(app_id);
    p_cb->app_state = APP_STATE_RESTARTING;
    p_cb->activate_cnt = 0U;
    (void)osEE_app_create_restart_task(app_id);
    if ((p_db != NULL) && (p_db->is_memory_protected != FALSE)) {
        osEE_hal_mp_setup_app_ranges(app_id, OSEE_TRUE);
    }
    return E_OK;
}

StatusType osEE_allow_access(ApplicationType app_id)
{
    OsEE_AppCB *p_cb;

    if (app_id >= (ApplicationType)OS_APP_MAX_NUM) {
        return E_OS_ID;
    }
    p_cb = &osEE_app_cb[app_id];
    if (p_cb->app_state != APP_STATE_RESTARTING) {
        return E_OS_STATE;
    }
    p_cb->app_state = APP_STATE_ACCESSIBLE;
    p_cb->restart_task_active = FALSE;
    osEE_hal_mp_setup_app_ranges(app_id, OSEE_TRUE);
    return E_OK;
}

void osEE_set_current_application(ApplicationType app_id)
{
    OsEE_CCB *p_ccb = osEE_prot_get_ccb();

    osEE_current_app = app_id;
    osEE_current_app_explicit = TRUE;
    if (p_ccb != NULL) {
        if (app_id < (ApplicationType)OS_APP_MAX_NUM) {
            p_ccb->p_curr_app = &osEE_app_runtime[app_id];
            p_ccb->p_curr_app->p_db = osEE_app_db_valid(app_id);
            p_ccb->p_curr_app->p_cb = &osEE_app_cb[app_id];
            p_ccb->p_curr_app->app_id = app_id;
        } else {
            p_ccb->p_curr_app = NULL;
        }
    }
}

ApplicationType osEE_get_current_application_id(void)
{
    OsEE_CCB *p_ccb = osEE_prot_get_ccb();
    OsEE_TDB *p_curr;
    ApplicationType app;

    if (osEE_current_app_explicit != FALSE) {
        return osEE_current_app;
    }
    if ((p_ccb != NULL) && (p_ccb->p_curr_app != NULL)) {
        return p_ccb->p_curr_app->app_id;
    }
    if ((p_ccb != NULL) && (p_ccb->p_curr != NULL)) {
        p_curr = p_ccb->p_curr;
        app = osEE_tdb_app_id(p_curr);
        if (app < (ApplicationType)OS_APP_MAX_NUM) {
            return app;
        }
    }
    return osEE_current_app;
}

ApplicationType osEE_get_current_app_id(void)
{
    return osEE_get_current_application_id();
}

StatusType osEE_register_protection_hook(OsEE_ProtectionHookType hook)
{
    osEE_registered_protection_hook = hook;
    return E_OK;
}

StatusType osEE_register_application_hook(ApplicationType app,
                                          OsEE_ApplicationHookType hook)
{
    if (app >= (ApplicationType)OS_APP_MAX_NUM) {
        return E_OS_ID;
    }
    osEE_registered_app_hook[app] = hook;
    return E_OK;
}

StatusType osEE_register_user_hook(OsEE_UserHookType hook)
{
    osEE_registered_user_hook = hook;
    return E_OK;
}

/*==============================================================================
 * Protection error entry and policy dispatch
 *============================================================================*/

static void osEE_protection_terminate_current_task(void)
{
    OsEE_TDB *p_curr;

    if ((osEE_get_curr_core() == NULL) ||
        (osEE_get_curr_core()->p_ccb == NULL)) {
        return;
    }
    p_curr = osEE_get_curr_task();
    if ((p_curr == NULL) || (p_curr->p_tcb == NULL)) {
        return;
    }
    osEE_release_task_mutexes(p_curr);
    p_curr->p_tcb->current_num_of_act = 0U;
    p_curr->p_tcb->status = OSEE_TASK_SUSPENDED;
    p_curr->p_tcb->current_prio = p_curr->ready_prio;
}

static void osEE_protection_apply_policy(StatusType error,
                                         OsEE_ProtectionReturnType policy)
{
    ApplicationType app = osEE_get_current_application_id();

    switch (policy) {
    case OSEE_PROTECTION_IGNORE:
        break;
    case OSEE_PROTECTION_TERMINATE_TASK:
        osEE_protection_terminate_current_task();
        break;
    case OSEE_PROTECTION_TERMINATE_APPLICATION:
        if (app != INVALID_APPLICATION) {
            (void)osEE_app_terminate(app);
        }
        break;
    case OSEE_PROTECTION_RESTART_APPLICATION:
        if (app != INVALID_APPLICATION) {
            (void)osEE_app_restart(app);
        }
        break;
    case OSEE_PROTECTION_RESTART_SYSTEM:
        osEE_ForceShutdown(E_OS_RESTART);
        break;
    case OSEE_PROTECTION_SHUTDOWN_ALL_CORES:
#if (!defined(OSEE_SINGLECORE))
        /* Delegate to the multicore shutdown hook when present. */
        {
            extern void osEE_hal_signal_core_shutdown_os(CoreIdType core_id);
            CoreIdType core;

            for (core = 0U; core < (CoreIdType)OS_CORE_NUM; ++core) {
                if (core != osEE_get_curr_core_id()) {
                    osEE_hal_signal_core_shutdown_os(core);
                }
            }
        }
#endif /* !OSEE_SINGLECORE */
        osEE_ForceShutdown(error);
        break;
    case OSEE_PROTECTION_SHUTDOWN:
    default:
        osEE_ForceShutdown(error);
        break;
    }
}

StatusType osEE_ar_call_protection_error(StatusType error,
                                         uint32_t param1,
                                         uint32_t param2)
{
    OsEE_ProtectionHookType hook;
    OsEE_ProtectionReturnType policy;
    OsEE_CDB *p_cdb = osEE_prot_get_cdb();
    OsEE_CCB *p_ccb = (p_cdb != NULL) ? p_cdb->p_ccb : NULL;
    OsEE_os_context prev_ctx = OSEE_KERNEL_CTX;
    ApplicationType app;

    if (osEE_in_protection_hook != FALSE) {
        osEE_ForceShutdown(E_OS_SYS_INTERNAL_DEADLOCK);
        return E_OS_SYS_INTERNAL_DEADLOCK;
    }

    osEE_in_protection_hook = TRUE;
    osEE_last_protection_error = error;
    osEE_last_protection_param1 = param1;
    osEE_last_protection_param2 = param2;
    if (p_ccb != NULL) {
        p_ccb->last_error = error;
#if (defined(OSEE_HAS_CONTEXT))
        prev_ctx = p_ccb->os_context;
        p_ccb->os_context = OSEE_PROTECTIONHOOK_CTX;
#endif /* OSEE_HAS_CONTEXT */
    }

#if (defined(OSEE_HAS_DFX))
    Dfx_SaveErrorSnapshot((uint32_t)error, param1);
#endif /* OSEE_HAS_DFX */
#if (defined(OSEE_HAS_ARTI))
    osEE_arti_record_event(ARTI_EVENT_PROTECTION_ERROR, (uint16_t)error,
                           (uint16_t)param1, (uint16_t)param2);
#endif /* OSEE_HAS_ARTI */

    osEE_protection_hal_dem_report(error);
    osEE_protection_hal_dlt_report(error, param1, param2);
    app = osEE_get_current_application_id();
    osEE_call_application_hook(app, error);
    osEE_call_user_hook(error);

    hook = osEE_registered_protection_hook;
    if (hook != NULL) {
        policy = hook(error);
    } else {
        policy = ProtectionHook(error);
    }

    osEE_protection_apply_policy(error, policy);

    if (p_ccb != NULL) {
#if (defined(OSEE_HAS_CONTEXT))
        p_ccb->os_context = prev_ctx;
#endif /* OSEE_HAS_CONTEXT */
    }
    osEE_in_protection_hook = FALSE;
    return E_OK;
}

StatusType osEE_get_last_protection_error(void)
{
    return osEE_last_protection_error;
}

uint32_t osEE_get_last_protection_param1(void)
{
    return osEE_last_protection_param1;
}

uint32_t osEE_get_last_protection_param2(void)
{
    return osEE_last_protection_param2;
}

/*==============================================================================
 * Service protection and access / ownership APIs
 *============================================================================*/

OsEE_bool osEE_check_app_object_access(ApplicationType app_id,
                                       OsEE_AccessMask mask)
{
    const OsEE_AppDB *p_db;

    if (app_id >= (ApplicationType)OS_APP_MAX_NUM) {
        return FALSE;
    }
    p_db = osEE_app_db_valid(app_id);
    if (p_db == NULL) {
        return FALSE;
    }
    if ((p_db->access_mask & OSEE_ACCESS_GLOBAL) != 0UL) {
        return TRUE;
    }
    return ((p_db->access_mask & mask) == mask) ? TRUE : FALSE;
}

ApplicationType GetApplicationID(TaskType TaskID)
{
    OsEE_TDB *p_tdb;
    ApplicationType app;

    if (TaskID == INVALID_TASK) {
        return INVALID_APPLICATION;
    }
    p_tdb = osEE_find_tdb(TaskID);
    if (p_tdb != NULL) {
        app = osEE_tdb_app_id(p_tdb);
        if (app < (ApplicationType)OS_APP_MAX_NUM) {
            return app;
        }
    }
    for (app = 0U; app < (ApplicationType)OS_APP_MAX_NUM; ++app) {
        const OsEE_AppDB *p_db = osEE_app_db_runtime[app];

        if (p_db == NULL) {
            continue;
        }
        if (osEE_app_table_contains(p_db->p_task_table, p_db->task_num,
                                    TaskID) != FALSE) {
            return app;
        }
        if (osEE_app_isr_table_contains(p_db->p_isr2_table, p_db->isr2_num,
                                        (ISRType)TaskID) != FALSE) {
            return app;
        }
    }
    return INVALID_APPLICATION;
}

ApplicationType GetCurrentApplicationID(void)
{
    return osEE_get_current_application_id();
}

FUNC(StatusType, OS_CODE)
  CheckObjectAccess
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC)    Object,
  VAR(AccessType, AUTOMATIC)      Access
)
{
    if ((Application >= (ApplicationType)OS_APP_MAX_NUM) ||
        (Object == INVALID_OBJECT_ID)) {
        return E_OS_ID;
    }
    return (osEE_check_object_access(Application, Object,
                                     (OsEE_AccessMask)Access) == TRUE)
               ? E_OK : E_OS_ACCESS;
}

FUNC(StatusType, OS_CODE)
  CheckObjectOwnership
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(ObjectIDType, AUTOMATIC)    Object
)
{
    if ((Application >= (ApplicationType)OS_APP_MAX_NUM) ||
        (Object == INVALID_OBJECT_ID)) {
        return E_OS_ID;
    }
    return (osEE_check_object_ownership(Application, Object) == TRUE)
               ? E_OK : E_OS_ACCESS;
}

static OsEE_bool osEE_range_contains(OsEE_addr start, OsEE_addr end,
                                     OsEE_addr address, MemSize size)
{
    uintptr_t s = (uintptr_t)start;
    uintptr_t e = (uintptr_t)end;
    uintptr_t a = (uintptr_t)address;

    if ((s == 0U) && (e == 0U)) {
        return FALSE;
    }
    if ((e <= s) || (size == 0U)) {
        return FALSE;
    }
    if ((a < s) || (a >= e)) {
        return FALSE;
    }
    return (size <= (MemSize)(e - a)) ? TRUE : FALSE;
}

OSEE_PROT_WEAK OsEE_bool osEE_hal_mp_check_access(ApplicationType app_id,
                                                  OsEE_addr address,
                                                  MemSize size,
                                                  OsEE_AccessMask access)
{
    const OsEE_AppDB *p_db;
    OsEE_bool any_range;
    OsEE_bool ok;

    if (app_id >= (ApplicationType)OS_APP_MAX_NUM) {
        return OSEE_FALSE;
    }
    p_db = osEE_app_db_valid(app_id);
    if (p_db == NULL) {
        return OSEE_FALSE;
    }
    any_range = (((uintptr_t)p_db->code_start != 0U) ||
                 ((uintptr_t)p_db->code_end != 0U) ||
                 ((uintptr_t)p_db->data_start != 0U) ||
                 ((uintptr_t)p_db->data_end != 0U)) ? TRUE : FALSE;
    if (any_range == FALSE) {
        /* Unconfigured legacy applications have unrestricted memory. */
        return OSEE_TRUE;
    }
    if ((size == 0U) || ((uintptr_t)address == 0U)) {
        return OSEE_FALSE;
    }
    if (access == OSEE_ACCESS_NONE) {
        return OSEE_FALSE;
    }
    ok = OSEE_TRUE;
    if ((access & OSEE_ACCESS_READ) != 0UL) {
        if ((osEE_range_contains(p_db->code_start, p_db->code_end,
                                 address, size) == FALSE) &&
            (osEE_range_contains(p_db->data_start, p_db->data_end,
                                 address, size) == FALSE)) {
            ok = OSEE_FALSE;
        }
    }
    if ((access & OSEE_ACCESS_WRITE) != 0UL) {
        if (osEE_range_contains(p_db->data_start, p_db->data_end,
                                address, size) == FALSE) {
            ok = OSEE_FALSE;
        }
    }
    if ((access & OSEE_ACCESS_EXEC) != 0UL) {
        if (osEE_range_contains(p_db->code_start, p_db->code_end,
                                address, size) == FALSE) {
            ok = OSEE_FALSE;
        }
    }
    if ((access & OSEE_ACCESS_STACK) != 0UL) {
        if ((osEE_range_contains(p_db->data_start, p_db->data_end,
                                 address, size) == FALSE) &&
            (osEE_range_contains(p_db->code_start, p_db->code_end,
                                 address, size) == FALSE)) {
            ok = OSEE_FALSE;
        }
    }
    return ok;
}

FUNC(StatusType, OS_CODE)
  CheckTaskMemoryAccess
(
  VAR(TaskType, AUTOMATIC)                 TaskID,
  VAR(MemoryStartAddressType, AUTOMATIC)   Address,
  VAR(MemorySizeType, AUTOMATIC)           Size,
  VAR(AccessType, AUTOMATIC)               Access
)
{
    ApplicationType app = GetApplicationID(TaskID);

    if ((app >= (ApplicationType)OS_APP_MAX_NUM) ||
        (app == INVALID_APPLICATION)) {
        return E_OS_ID;
    }
    return (osEE_hal_mp_check_access(app, (OsEE_addr)Address, Size,
                                     (OsEE_AccessMask)Access) == OSEE_TRUE)
               ? E_OK : E_OS_ACCESS;
}

FUNC(StatusType, OS_CODE)
  CheckISRMemoryAccess
(
  VAR(ISRType, AUTOMATIC)                  ISRID,
  VAR(MemoryStartAddressType, AUTOMATIC)   Address,
  VAR(MemorySizeType, AUTOMATIC)           Size,
  VAR(AccessType, AUTOMATIC)               Access
)
{
    OsEE_TDB *p_tdb = osEE_find_tdb((TaskType)ISRID);
    ApplicationType app;

    if ((p_tdb != NULL) &&
        (p_tdb->task_type != OSEE_TASK_TYPE_ISR2)) {
        return E_OS_ID;
    }
    app = GetApplicationID((TaskType)ISRID);
    if ((app >= (ApplicationType)OS_APP_MAX_NUM) ||
        (app == INVALID_APPLICATION)) {
        return E_OS_ID;
    }
    return (osEE_hal_mp_check_access(app, (OsEE_addr)Address, Size,
                                     (OsEE_AccessMask)Access) == OSEE_TRUE)
               ? E_OK : E_OS_ACCESS;
}

FUNC(StatusType, OS_CODE)
  TerminateApplication
(
  VAR(ApplicationType, AUTOMATIC) Application,
  VAR(RestartType, AUTOMATIC)     RestartOption
)
{
    ApplicationType caller;

    if (Application >= (ApplicationType)OS_APP_MAX_NUM) {
        return E_OS_ID;
    }
    if ((RestartOption != OSEE_NO_RESTART) &&
        (RestartOption != OSEE_RESTART)) {
        return E_OS_VALUE;
    }
    caller = osEE_get_current_application_id();
    if ((caller < (ApplicationType)OS_APP_MAX_NUM) &&
        (caller != INVALID_APPLICATION) &&
        (caller != Application) &&
        (osEE_app_is_privileged(caller) == FALSE) &&
        (osEE_app_is_kernel_ctx() == FALSE)) {
        return E_OS_ACCESS;
    }
    if (RestartOption == OSEE_RESTART) {
        return osEE_app_restart(Application);
    }
    return osEE_app_terminate(Application);
}

FUNC(StatusType, OS_CODE)
  AllowAccess
(
  void
)
{
    ApplicationType app = osEE_get_current_application_id();

    if (app >= (ApplicationType)OS_APP_MAX_NUM) {
        return E_OS_ID;
    }
    return osEE_allow_access(app);
}

/*==============================================================================
 * Priority cap used by trusted functions
 *============================================================================*/

static uint16_t osEE_prio_cap_core_index(void)
{
    CoreIdType core = osEE_get_curr_core_id();

    if ((OsEE_reg)core >= (OsEE_reg)OSEE_PRIO_CAP_CORES) {
        return 0U;
    }
    return (uint16_t)core;
}

void osEE_scheduler_reset_prio_cap(void)
{
    uint16_t core;
    uint16_t i;

    for (core = 0U; core < (uint16_t)OSEE_PRIO_CAP_CORES; ++core) {
        osEE_prio_cap_depth[core] = 0U;
        for (i = 0U; i < (uint16_t)OSEE_PRIO_CAP_MAX_DEPTH; ++i) {
            osEE_prio_cap_stack[core][i].p_tdb = NULL;
            osEE_prio_cap_stack[core][i].old_prio = 0U;
        }
    }
}

void osEE_scheduler_set_prio_cap(TaskPrio app_prio)
{
    uint16_t core = osEE_prio_cap_core_index();
    uint8_t depth = osEE_prio_cap_depth[core];
    OsEE_CCB *p_ccb = osEE_prot_get_ccb();
    OsEE_TDB *p_tdb = ((p_ccb != NULL) && (p_ccb->p_curr != NULL))
                          ? p_ccb->p_curr : NULL;

    if (depth >= (uint8_t)OSEE_PRIO_CAP_MAX_DEPTH) {
        return;
    }
    osEE_prio_cap_stack[core][depth].p_tdb = p_tdb;
    osEE_prio_cap_stack[core][depth].old_prio =
        ((p_tdb != NULL) && (p_tdb->p_tcb != NULL))
            ? p_tdb->p_tcb->current_prio : (TaskPrio)0U;
    osEE_prio_cap_depth[core] = (uint8_t)(depth + 1U);
    if ((p_tdb != NULL) && (p_tdb->p_tcb != NULL) &&
        (p_tdb->p_tcb->current_prio > app_prio)) {
        p_tdb->p_tcb->current_prio = app_prio;
    }
}

void osEE_scheduler_restore_prio_cap(void)
{
    uint16_t core = osEE_prio_cap_core_index();
    uint8_t depth = osEE_prio_cap_depth[core];
    OsEE_TDB *p_tdb;
    TaskPrio old_prio;

    if (depth == 0U) {
        return;
    }
    --depth;
    osEE_prio_cap_depth[core] = depth;
    p_tdb = osEE_prio_cap_stack[core][depth].p_tdb;
    old_prio = osEE_prio_cap_stack[core][depth].old_prio;
    if ((p_tdb != NULL) && (p_tdb->p_tcb != NULL)) {
        p_tdb->p_tcb->current_prio = old_prio;
    }
}

/*==============================================================================
 * Trusted functions
 *============================================================================*/

#if defined(OSEE_HAS_TRUSTED_FUNCTION)
StatusType osEE_trusted_function_register(TrustedFunctionIndexType index,
                                          ApplicationType owner,
                                          P2FUNC(void, OS_APPL_CODE, func)
                                            (TrustedFunctionParameterRefType))
{
    return osEE_trusted_function_register_ex(index, owner, (uint32_t)index,
                                             func, OSEE_FALSE);
}

StatusType osEE_trusted_function_register_ex(TrustedFunctionIndexType index,
                                             ApplicationType target_app,
                                             uint32_t func_id,
                                             P2FUNC(void, OS_APPL_CODE, func)
                                               (TrustedFunctionParameterRefType),
                                             OsEE_bool param_check)
{
    if ((index >= (TrustedFunctionIndexType)OSEE_TRUSTED_FUNCTION_NUMBER) ||
        (func == NULL) ||
        ((target_app != INVALID_APPLICATION) &&
         (target_app >= (ApplicationType)OS_APP_MAX_NUM))) {
        return E_OS_ID;
    }
    osEE_trusted_funcs[index].owner = target_app;
    osEE_trusted_funcs[index].func_id = func_id;
    osEE_trusted_funcs[index].func = func;
    osEE_trusted_funcs[index].used = OSEE_TRUE;
    osEE_trusted_funcs[index].param_check = param_check;
    return E_OK;
}

const OsEE_TrustedFunctionType *osEE_trusted_function_get(
    TrustedFunctionIndexType index)
{
    if (index >= (TrustedFunctionIndexType)OSEE_TRUSTED_FUNCTION_NUMBER) {
        return NULL;
    }
    if (osEE_trusted_funcs[index].used == OSEE_FALSE) {
        return NULL;
    }
    return &osEE_trusted_funcs[index];
}

static StatusType osEE_trusted_function_invoke(TrustedFunctionIndexType index,
                                               TrustedFunctionParameterRefType
                                                 p_params)
{
    OsEE_TrustedFunctionType *p_entry;
    ApplicationType caller_app;
    ApplicationType target_app;
    const OsEE_AppDB *p_target_db;
    OsEE_AppCB *p_target_cb;
    OsEE_reg flags;

    if (index >= (TrustedFunctionIndexType)OSEE_TRUSTED_FUNCTION_NUMBER) {
        return E_OS_ID;
    }
    p_entry = &osEE_trusted_funcs[index];
    if ((p_entry->used == OSEE_FALSE) || (p_entry->func == NULL)) {
        return E_OS_ID;
    }
    if (p_params == NULL) {
        return E_OS_PARAM_POINTER;
    }

    caller_app = osEE_get_current_application_id();
    target_app = p_entry->owner;
    if (target_app == INVALID_APPLICATION) {
        target_app = caller_app;
    }
    if (target_app >= (ApplicationType)OS_APP_MAX_NUM) {
        return E_OS_ACCESS;
    }
    p_target_db = osEE_app_db_valid(target_app);
    p_target_cb = &osEE_app_cb[target_app];
    if ((p_target_db == NULL) ||
        (p_target_cb->app_state != APP_STATE_ACCESSIBLE)) {
        return E_OS_ACCESS;
    }
    if (p_target_db->core_id != osEE_get_curr_core_id()) {
        return E_OS_ACCESS;
    }
    if (p_target_cb->trusted_func_calls_counter >=
        (uint8_t)OSEE_TRUSTED_FUNCTION_MAX_NESTING) {
        return E_OS_LIMIT;
    }
    if (p_entry->param_check != OSEE_FALSE) {
        /* Parameters are validated at the service boundary; NULL checked. */
        if (p_params->p_param == NULL) {
            return E_OS_PARAM_POINTER;
        }
    }

    flags = osEE_hal_begin_nested_primitive();
    ++p_target_cb->trusted_func_calls_counter;
    osEE_hal_mp_disable_app_isr2(target_app, OSEE_TRUE);
    if (p_target_db->is_memory_protected != FALSE) {
        osEE_hal_mp_setup_app_ranges(target_app, OSEE_TRUE);
    }
    osEE_set_current_application(target_app);
    osEE_scheduler_set_prio_cap(p_target_db->app_prio);
    osEE_hal_end_nested_primitive(flags);

    p_entry->func(p_params);

    flags = osEE_hal_begin_nested_primitive();
    osEE_scheduler_restore_prio_cap();
    if ((caller_app < (ApplicationType)OS_APP_MAX_NUM) &&
        (osEE_app_db_valid(caller_app) != NULL)) {
        const OsEE_AppDB *p_caller_db = osEE_app_db_valid(caller_app);

        if (p_caller_db->is_memory_protected != FALSE) {
            osEE_hal_mp_setup_app_ranges(caller_app, OSEE_TRUE);
        }
        osEE_set_current_application(caller_app);
    } else {
        osEE_set_current_application(INVALID_APPLICATION);
    }
    osEE_hal_mp_disable_app_isr2(target_app, OSEE_FALSE);
    if (p_target_cb->trusted_func_calls_counter > 0U) {
        --p_target_cb->trusted_func_calls_counter;
    }
    osEE_hal_end_nested_primitive(flags);
    return E_OK;
}

StatusType osEE_call_trusted_function(TrustedFunctionIndexType index,
                                      OsEE_TrustedFunctionParameter param)
{
    OsEE_TrustedFunctionParameter local = param;

    return osEE_trusted_function_invoke(index, &local);
}

FUNC(StatusType, OS_CODE)
  CallTrustedFunction
(
  VAR(TrustedFunctionIndexType, AUTOMATIC)        FunctionIndex,
  VAR(TrustedFunctionParameterRefType, AUTOMATIC) FunctionParams
)
{
    if (FunctionParams == NULL) {
        return E_OS_PARAM_POINTER;
    }
    return osEE_trusted_function_invoke(FunctionIndex, FunctionParams);
}
#endif /* OSEE_HAS_TRUSTED_FUNCTION */

/*==============================================================================
 * Peripheral access protection
 *============================================================================*/

static boolean osEE_peripheral_check(ApplicationType app_id,
                                     OsEE_addr addr,
                                     MemSize size,
                                     OsEE_AccessMask access)
{
    const OsEE_AppDB *p_db;
    uintptr_t start;
    uintptr_t end;
    uintptr_t a;
    OsEE_bool configured;
    OsEE_AccessMask required;

    if (app_id == INVALID_APPLICATION) {
        return TRUE;
    }
    if (app_id >= (ApplicationType)OS_APP_MAX_NUM) {
        return FALSE;
    }
    p_db = osEE_app_db_valid(app_id);
    if (p_db == NULL) {
        return FALSE;
    }
    if (size == 0U) {
        return FALSE;
    }
    start = (uintptr_t)p_db->periph_start;
    end = (uintptr_t)p_db->periph_end;
    configured = (((start != 0U) || (end != 0U)) ? TRUE : FALSE);
    a = (uintptr_t)addr;

    if (configured != FALSE) {
        if ((end <= start) || (a < start) || (a >= end) ||
            (size > (MemSize)(end - a))) {
            (void)osEE_ar_call_protection_error(E_OS_PROTECTION_PERIPHERAL,
                                                (uint32_t)a,
                                                (uint32_t)size);
            return FALSE;
        }
    } else if (osEE_app_is_privileged(app_id) == FALSE) {
        (void)osEE_ar_call_protection_error(E_OS_PROTECTION_PERIPHERAL,
                                            (uint32_t)a, (uint32_t)size);
        return FALSE;
    }

    if (osEE_app_is_privileged(app_id) == TRUE) {
        return TRUE;
    }
    required = access;
    if (access == OSEE_ACCESS_NONE) {
        return FALSE;
    }
    if ((p_db->access_mask & required) != required) {
        (void)osEE_ar_call_protection_error(E_OS_ACCESS,
                                            (uint32_t)a, (uint32_t)size);
        return FALSE;
    }
    return TRUE;
}

uint8_t osEE_read_peripheral8(OsEE_addr addr)
{
    if (osEE_peripheral_check(osEE_get_current_application_id(), addr, 1U,
                              OSEE_ACCESS_READ) == FALSE) {
        return 0U;
    }
    return *(volatile uint8_t *)addr;
}

uint16_t osEE_read_peripheral16(OsEE_addr addr)
{
    if (osEE_peripheral_check(osEE_get_current_application_id(), addr, 2U,
                              OSEE_ACCESS_READ) == FALSE) {
        return 0U;
    }
    return *(volatile uint16_t *)addr;
}

uint32_t osEE_read_peripheral32(OsEE_addr addr)
{
    if (osEE_peripheral_check(osEE_get_current_application_id(), addr, 4U,
                              OSEE_ACCESS_READ) == FALSE) {
        return 0U;
    }
    return *(volatile uint32_t *)addr;
}

void osEE_write_peripheral8(OsEE_addr addr, uint8_t value)
{
    if (osEE_peripheral_check(osEE_get_current_application_id(), addr, 1U,
                              OSEE_ACCESS_WRITE) != FALSE) {
        *(volatile uint8_t *)addr = value;
    }
}

void osEE_write_peripheral16(OsEE_addr addr, uint16_t value)
{
    if (osEE_peripheral_check(osEE_get_current_application_id(), addr, 2U,
                              OSEE_ACCESS_WRITE) != FALSE) {
        *(volatile uint16_t *)addr = value;
    }
}

void osEE_write_peripheral32(OsEE_addr addr, uint32_t value)
{
    if (osEE_peripheral_check(osEE_get_current_application_id(), addr, 4U,
                              OSEE_ACCESS_WRITE) != FALSE) {
        *(volatile uint32_t *)addr = value;
    }
}

void osEE_modify_peripheral8(OsEE_addr addr, uint8_t mask, uint8_t value)
{
    volatile uint8_t *p_reg;

    if (osEE_peripheral_check(osEE_get_current_application_id(), addr, 1U,
                              OSEE_ACCESS_READ | OSEE_ACCESS_WRITE) == FALSE) {
        return;
    }
    p_reg = (volatile uint8_t *)addr;
    *p_reg = (uint8_t)((*p_reg & (uint8_t)(~mask)) | (value & mask));
}

void osEE_modify_peripheral16(OsEE_addr addr, uint16_t mask, uint16_t value)
{
    volatile uint16_t *p_reg;

    if (osEE_peripheral_check(osEE_get_current_application_id(), addr, 2U,
                              OSEE_ACCESS_READ | OSEE_ACCESS_WRITE) == FALSE) {
        return;
    }
    p_reg = (volatile uint16_t *)addr;
    *p_reg = (uint16_t)((*p_reg & (uint16_t)(~mask)) | (value & mask));
}

void osEE_modify_peripheral32(OsEE_addr addr, uint32_t mask, uint32_t value)
{
    volatile uint32_t *p_reg;

    if (osEE_peripheral_check(osEE_get_current_application_id(), addr, 4U,
                              OSEE_ACCESS_READ | OSEE_ACCESS_WRITE) == FALSE) {
        return;
    }
    p_reg = (volatile uint32_t *)addr;
    *p_reg = (uint32_t)((*p_reg & ~mask) | (value & mask));
}

#if (defined(OSEE_HAS_PERIPHERAL_PROTECTION))
FUNC(uint8_t, OS_CODE) ReadPeripheral8(VAR(uintptr_t, AUTOMATIC) addr)
{
    return osEE_read_peripheral8((OsEE_addr)addr);
}

FUNC(uint16_t, OS_CODE) ReadPeripheral16(VAR(uintptr_t, AUTOMATIC) addr)
{
    return osEE_read_peripheral16((OsEE_addr)addr);
}

FUNC(uint32_t, OS_CODE) ReadPeripheral32(VAR(uintptr_t, AUTOMATIC) addr)
{
    return osEE_read_peripheral32((OsEE_addr)addr);
}

FUNC(void, OS_CODE) WritePeripheral8(VAR(uintptr_t, AUTOMATIC) addr,
                                     VAR(uint8_t, AUTOMATIC) value)
{
    osEE_write_peripheral8((OsEE_addr)addr, value);
}

FUNC(void, OS_CODE) WritePeripheral16(VAR(uintptr_t, AUTOMATIC) addr,
                                      VAR(uint16_t, AUTOMATIC) value)
{
    osEE_write_peripheral16((OsEE_addr)addr, value);
}

FUNC(void, OS_CODE) WritePeripheral32(VAR(uintptr_t, AUTOMATIC) addr,
                                      VAR(uint32_t, AUTOMATIC) value)
{
    osEE_write_peripheral32((OsEE_addr)addr, value);
}

FUNC(void, OS_CODE) ModifyPeripheral8(VAR(uintptr_t, AUTOMATIC) addr,
                                      VAR(uint8_t, AUTOMATIC) mask,
                                      VAR(uint8_t, AUTOMATIC) value)
{
    osEE_modify_peripheral8((OsEE_addr)addr, mask, value);
}

FUNC(void, OS_CODE) ModifyPeripheral16(VAR(uintptr_t, AUTOMATIC) addr,
                                       VAR(uint16_t, AUTOMATIC) mask,
                                       VAR(uint16_t, AUTOMATIC) value)
{
    osEE_modify_peripheral16((OsEE_addr)addr, mask, value);
}

FUNC(void, OS_CODE) ModifyPeripheral32(VAR(uintptr_t, AUTOMATIC) addr,
                                       VAR(uint32_t, AUTOMATIC) mask,
                                       VAR(uint32_t, AUTOMATIC) value)
{
    osEE_modify_peripheral32((OsEE_addr)addr, mask, value);
}
#endif /* OSEE_HAS_PERIPHERAL_PROTECTION */

#endif /* OSEE_HAS_PROTECTION_API */
