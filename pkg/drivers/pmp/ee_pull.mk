# ###*B*###
# SmartCarOs, version 3
# Copyright (C) 2026 SmartCarOs contributors
# GPL v2 or later
# ###*E*###

## \file    ee_pull.mk
## \brief   Pull file for RISC-V PMP driver.

ifeq ($(call iseeopt, OSEE_HAS_MEMORY_PROTECTION), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/drivers/pmp/Mm_Pmp.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/drivers/pmp/Mm_Pmp.c
else ifeq ($(call iseeopt, OSEE_HAS_PMP), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/drivers/pmp/Mm_Pmp.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/drivers/pmp/Mm_Pmp.c
else ifeq ($(call iseeopt, OSEE_HAS_MPU), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/drivers/pmp/Mm_Pmp.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/drivers/pmp/Mm_Pmp.c
endif
