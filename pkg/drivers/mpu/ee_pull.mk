# ###*B*###
# SmartCarOs, version 3
# Copyright (C) 2026 SmartCarOs contributors
# GPL v2 or later
# ###*E*###

## \file    ee_pull.mk
## \brief   Pull file for MPU driver.

ifeq ($(call iseeopt, OSEE_HAS_MEMORY_PROTECTION), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/drivers/mpu/Mm_Mpu.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/drivers/mpu/Mm_Mpu.c
else ifeq ($(call iseeopt, OSEE_HAS_MPU), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/drivers/mpu/Mm_Mpu.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/drivers/mpu/Mm_Mpu.c
endif
