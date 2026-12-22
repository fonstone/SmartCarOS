/**
 * @file    ee_cortex_m_dfx.c
 * @brief   Cortex-M DFX register dump, stack trace and performance counters.
 */

#include "ee_internal.h"
#include "ee_std_dfx.h"
#include "ee_cortex_m_irq.h"
#include "ee_cortex_m_swfrt.h"

#if (defined(OSEE_HAS_DFX))

#define OSEE_CORTEX_M_DWT_BASE      0xE0001000UL
#define OSEE_CORTEX_M_DWT_CTRL      (OSEE_CORTEX_M_DWT_BASE + 0x00UL)
#define OSEE_CORTEX_M_DWT_CYCCNT    (OSEE_CORTEX_M_DWT_BASE + 0x04UL)

uint32_t osEE_dfx_hal_get_tick(void)
{
    return osEE_cortex_m_swfrt_get_current_time();
}

uint32_t osEE_dfx_hal_get_cycle_count(void)
{
#if defined(__ARM_ARCH_7M__) || defined(__ARM_ARCH_7EM__) || \
    defined(__ARM_ARCH_8M_MAIN__) || defined(__ARM_ARCH_8M_BASE__)
    return OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_DWT_CYCCNT);
#else
    return osEE_cortex_m_swfrt_get_current_time();
#endif
}

uint32_t osEE_dfx_hal_get_instret_count(void)
{
    return 0U;
}

uintptr_t *osEE_dfx_hal_get_frame_pointer(void)
{
    uintptr_t *p_fp;

    __asm__ volatile ("mov %0, r7" : "=r"(p_fp));
    return p_fp;
}

void osEE_hal_dump_registers(Dfx_RegDumpType *p_dump)
{
    uint32_t msp;
    uint32_t psp;
    uint32_t control;
    uint32_t ipsr;
    uint32_t primask;
    uint32_t basepri;
    uint32_t cfsr;
    uint32_t hfsr;
    uint32_t mmfar;
    uint32_t bfar;
    uint32_t callee[8];
    const uint32_t *p_frame;
    uintptr_t frame_sp;
    uint32_t i;

    if (p_dump == NULL) {
        return;
    }
    for (i = 0U; i < DFX_REG_GPR_NUM; ++i) {
        p_dump->gpr[i] = 0U;
    }
    p_dump->pc = 0U;
    p_dump->sp = 0U;
    p_dump->lr = 0U;
    p_dump->status = 0U;
    p_dump->cause = 0U;
    p_dump->trapval = 0U;

    __asm__ volatile ("mrs %0, msp" : "=r"(msp));
    __asm__ volatile ("mrs %0, psp" : "=r"(psp));
    __asm__ volatile ("mrs %0, control" : "=r"(control));
    __asm__ volatile ("mrs %0, ipsr" : "=r"(ipsr));
    __asm__ volatile ("mrs %0, primask" : "=r"(primask));
    __asm__ volatile ("mrs %0, basepri" : "=r"(basepri));
    __asm__ volatile ("stmia %0, {r4-r11}" : : "r"(callee) : "memory");

    cfsr = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_CFSR);
    hfsr = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_HFSR);
    mmfar = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_MMFAR);
    bfar = OSEE_CORTEX_M_REG32(OSEE_CORTEX_M_SCB_BFAR);

    frame_sp = ((control & 0x2UL) != 0UL) ? (uintptr_t)psp : (uintptr_t)msp;
    if (ipsr != 0U) {
        frame_sp = (psp != 0U) ? (uintptr_t)psp : (uintptr_t)msp;
    }
    p_dump->sp = (uint32_t)frame_sp;
    p_dump->status = ((control & 0x2UL) << 31U) |
                     ((primask & 0x1UL) << 16U) | (basepri & 0xFF00UL);
    p_dump->cause = ipsr;
    p_dump->trapval = (mmfar != 0U) ? mmfar :
                      ((bfar != 0U) ? bfar : (cfsr ^ hfsr));

    if ((frame_sp != 0U) &&
        ((frame_sp % (uintptr_t)sizeof(uint32_t)) == 0U)) {
        p_frame = (const uint32_t *)frame_sp;
        p_dump->gpr[0] = p_frame[0];
        p_dump->gpr[1] = p_frame[1];
        p_dump->gpr[2] = p_frame[2];
        p_dump->gpr[3] = p_frame[3];
        p_dump->gpr[12] = p_frame[4];
        p_dump->lr = p_frame[5];
        p_dump->pc = p_frame[6];
        p_dump->status = p_frame[7];
    }

    for (i = 0U; i < 8U; ++i) {
        p_dump->gpr[4U + i] = callee[i];
    }
}

#endif /* OSEE_HAS_DFX */
