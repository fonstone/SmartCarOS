/* ###*B*###
 * Erika Enterprise, version 3
 * 
 * Copyright (C) 2017 Evidence s.r.l.
 * 
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or (at
 * your option) any later version.
 * 
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License, version 2, for more details.
 * 
 * You should have received a copy of the GNU General Public License,
 * version 2, along with this program; if not, see
 * <https://www.gnu.org/licenses/old-licenses/gpl-2.0.html >.
 * 
 * This program is distributed to you subject to the following
 * clarifications and special exceptions to the GNU General Public
 * License, version 2.
 * 
 * THIRD PARTIES' MATERIALS
 * 
 * Certain materials included in this library are provided by third
 * parties under licenses other than the GNU General Public License. You
 * may only use, copy, link to, modify and redistribute this library
 * following the terms of license indicated below for third parties'
 * materials.
 * 
 * In case you make modified versions of this library which still include
 * said third parties' materials, you are obligated to grant this special
 * exception.
 * 
 * The complete list of Third party materials allowed with ERIKA
 * Enterprise version 3, together with the terms and conditions of each
 * license, is present in the file THIRDPARTY.TXT in the root of the
 * project.
 * ###*E*### */

/** \file	ee_cfg.h
 *  \brief	Common Configuration Collector.
 *
 *  This files is the collector between OS Configuration and Application
 *  Configuration.
 *
 *  \author	Giuseppe Serano
 *  \date	2016
 */

#if (defined(OS_EE_BUILD))
#include "ee_oscfg.h"
#else	/* OS_EE_BUILD */
#include "ee_applcfg.h"
#endif	/* OS_EE_BUILD */

/* Memory/service protection requires the OS-Application model.  Keep this
 * derivation here so every kernel configuration collector sees the same
 * feature gates. */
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
