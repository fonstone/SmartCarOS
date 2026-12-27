# ###*B*###
# SmartCarOs, version 3
#
# Copyright (C) 2026 SmartCarOs contributors
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or (at
# your option) any later version.
# ###*E*###

## \file    ee_drivers_cfg.mk
## \brief   SmartCarOs drivers configuration.

ifeq ($(call iseeopt, OSEE_HAS_MEMORY_PROTECTION), yes)
EE_SRCS += Mm_Mmu.c
EE_SRCS += Mm_Smmu.c
EE_SRCS += Mm_Mpu.c
EE_SRCS += Mm_Pmp.c
else
ifeq ($(call iseeopt, OSEE_HAS_MMU), yes)
EE_SRCS += Mm_Mmu.c
endif
ifeq ($(call iseeopt, OSEE_HAS_SMMU), yes)
EE_SRCS += Mm_Smmu.c
endif
ifeq ($(call iseeopt, OSEE_HAS_MPU), yes)
EE_SRCS += Mm_Mpu.c
endif
ifeq ($(call iseeopt, OSEE_HAS_PMP), yes)
EE_SRCS += Mm_Pmp.c
endif
endif # OSEE_HAS_MEMORY_PROTECTION
