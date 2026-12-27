/**
 * @file    ee_cfg.h
 * @brief   Host OS test configuration collector.
 */

#if (!defined(OSEE_HOST_CFG_H))
#define OSEE_HOST_CFG_H

#include "ee_oscfg.h"

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_OS_APPLICATIONS))
#ifndef OSEE_HAS_OS_APPLICATIONS
#define OSEE_HAS_OS_APPLICATIONS
#endif
#endif

#if (defined(OSEE_HAS_MEMORY_PROTECTION)) || \
    (defined(OSEE_HAS_SERVICE_PROTECTION)) || \
    (defined(OSEE_HAS_PROTECTION_HOOK)) || \
    (defined(OSEE_HAS_OS_APPLICATIONS)) || \
    (defined(OSEE_HAS_TRUSTED_FUNCTION)) || \
    (defined(OSEE_HAS_PERIPHERAL_PROTECTION))
#ifndef OSEE_HAS_PROTECTION_API
#define OSEE_HAS_PROTECTION_API
#endif
#endif

#endif /* !OSEE_HOST_CFG_H */
