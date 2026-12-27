# ###*B*###
# Erika Enterprise, version 3
# 
# Copyright (C) 2017 Evidence s.r.l.
# 
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or (at
# your option) any later version.
# 
# This program is distributed in the hope that it will be useful, but
# WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
# General Public License, version 2, for more details.
# 
# You should have received a copy of the GNU General Public License,
# version 2, along with this program; if not, see
# <https://www.gnu.org/licenses/old-licenses/gpl-2.0.html >.
# 
# This program is distributed to you subject to the following
# clarifications and special exceptions to the GNU General Public
# License, version 2.
# 
# THIRD PARTIES' MATERIALS
# 
# Certain materials included in this library are provided by third
# parties under licenses other than the GNU General Public License. You
# may only use, copy, link to, modify and redistribute this library
# following the terms of license indicated below for third parties'
# materials.
# 
# In case you make modified versions of this library which still include
# said third parties' materials, you are obligated to grant this special
# exception.
# 
# The complete list of Third party materials allowed with ERIKA
# Enterprise version 3, together with the terms and conditions of each
# license, is present in the file THIRDPARTY.TXT in the root of the
# project.
# ###*E*###

## \file	ee_pull.mk
## \brief	Pull file for FP Kernel Module.
##
## This makefile contains the list of files to be pulled into Erika Enterprise
## project to support OSEK Kernel.
##
## \author	Giuseppe Serano
## \date	2016

ifeq	($(call iseeopt,OS_EE_KERNEL_OSEK), yes)

OS_EE_PULL_MK_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_cfg.mk

OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_api_types.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_scheduler_types.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_kernel_types.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_api_dynamic.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_api_extension.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_api_osek.h

OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_scheduler.h

OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_api_dynamic.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_api_extension.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_api_osek.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_sched_entry_points.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_scheduler.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_sched_global.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_sched_partitioned.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_counter.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_counter_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_alarm.c

ifeq ($(call iseeopt, OSEE_HAS_SPINLOCKS), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_spinlock.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_spinlock.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/LIB/bmc/Bmc.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/LIB/bmc/Bmc_inline.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/LIB/bmc/Bmc_generic_inline.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/LIB/bmc/arch/arm/Bmc_arm_inline.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/LIB/bmc/arch/arm/Bmc_aarch64_inline.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/LIB/bmc/arch/powerpc/Bmc_ppc_inline.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/LIB/bmc/arch/tricore/Bmc_tc_inline.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/LIB/bmc/Bmc.c
endif

OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/LIB/MemMap/Lib_MemMap.h

ifeq ($(call iseeopt, OSEE_HAS_MEMORY_PROTECTION), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.c
else ifeq ($(call iseeopt, OSEE_HAS_SERVICE_PROTECTION), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.c
else ifeq ($(call iseeopt, OSEE_HAS_OS_APPLICATIONS), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.c
else ifeq ($(call iseeopt, OSEE_HAS_TRUSTED_FUNCTION), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.c
else ifeq ($(call iseeopt, OSEE_HAS_PERIPHERAL_PROTECTION), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.c
else ifeq ($(call iseeopt, OSEE_HAS_PROTECTION_HOOK), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_protection.c
endif

ifeq ($(call iseeopt, OSEE_HAS_SCHEDULE_TABLES), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_schedule_table.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_schedule_table.c
endif

ifeq ($(call iseeopt, OSEE_HAS_IOC), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_ioc.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_ioc.c
endif

ifneq ($(call iseeopt, OSEE_SINGLECORE), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_multicore.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_multicore.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_rpc.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_rpc.c
endif

ifeq ($(call iseeopt, OSEE_HAS_TIMING_PROTECTION), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_tp.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_tp.c
endif

ifeq ($(call iseeopt, OSEE_HAS_ARTI), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_trace.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_oo_trace.c
endif

# SmartCarOs layered object facade (Appendix A).
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_task_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_task_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_task_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_task_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_task_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_task_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_scheduler_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_scheduler_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_scheduler_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_scheduler_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_scheduler_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_scheduler_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_irq_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_irq_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_irq_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_irq_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_irq_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_irq_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_resource_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_resource_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_resource_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_resource_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_resource_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_resource_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_spinlock_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_spinlock_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_spinlock_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_spinlock_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_spinlock_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_spinlock_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_event_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_event_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_event_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_event_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_event_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_event_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_counter_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_counter_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_counter_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_counter_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_counter_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_counter_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_alarm_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_alarm_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_alarm_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_alarm_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_alarm_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_alarm_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_st_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_st_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_st_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_st_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_st_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_st_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_mc_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_mc_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_mc_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_mc_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_mc_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_mc_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_ioc_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_ioc_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_ioc_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_ioc_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_ioc_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_ioc_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_access_and_owner_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_access_and_owner_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_access_and_owner_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_access_and_owner_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_access_and_owner_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_access_and_owner_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_protection_hook_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_protection_hook_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_protection_hook_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_protection_hook_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_protection_hook_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_protection_hook_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_osa_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_osa_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_osa_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_osa_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_osa_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_osa_kernel.c
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_start_and_down_types_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_start_and_down_types_kernel.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_start_and_down_api.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_start_and_down_kernel.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_start_and_down_api.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/kernel/oo/ee_os_start_and_down_kernel.c

endif	#OS_EE_KERNEL_OSEK
