/**
 * @file    ee.h
 * @brief   Cortex-M application-facing collector.
 */

#ifndef OSEE_H
#define OSEE_H

#if (defined(__cplusplus))
extern "C" {
#endif

#include "ee_cfg.h"
#include "ee_platform_types.h"
#include "ee_compiler.h"
#include "ee_utils.h"

#if defined(OS_EE_ARCH_CORTEX_M_S32K1XX) || \
    defined(OS_EE_ARCH_CORTEX_M_S32K3XX) || \
    defined(OS_EE_ARCH_CORTEX_M_S32GXX) || \
    defined(OS_EE_ARCH_CORTEX_M_HI7XXX) || \
    defined(OS_EE_ARCH_CORTEX_M_HC32F4XX)
#include "ee_cortex_m_soc_override.h"
#endif

#include "ee_hal.h"
#include "ee_api.h"

#if (defined(__cplusplus))
}
#endif

#endif /* OSEE_H */
