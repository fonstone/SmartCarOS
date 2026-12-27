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

## \file    ee_pull.mk
## \brief   Pull file for SmartCarOs memory drivers (MMU/SMMU).
##
## 仅在启用内存保护时拉取。

ifeq ($(call iseeopt, OSEE_HAS_MEMORY_PROTECTION), yes)
OS_EE_PULL_MK_FILES += $(ERIKA_FILES)/pkg/drivers/ee_drivers_cfg.mk
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/drivers/mmu/Mm_Mmu.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/drivers/mmu/Mm_Mmu.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/drivers/smmu/Mm_Smmu.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/drivers/smmu/Mm_Smmu.c
else ifeq ($(call iseeopt, OSEE_HAS_MMU), yes)
OS_EE_PULL_MK_FILES += $(ERIKA_FILES)/pkg/drivers/ee_drivers_cfg.mk
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/drivers/mmu/Mm_Mmu.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/drivers/mmu/Mm_Mmu.c
else ifeq ($(call iseeopt, OSEE_HAS_SMMU), yes)
OS_EE_PULL_MK_FILES += $(ERIKA_FILES)/pkg/drivers/ee_drivers_cfg.mk
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/drivers/smmu/Mm_Smmu.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/drivers/smmu/Mm_Smmu.c
endif # OSEE_HAS_MEMORY_PROTECTION
