# SmartCarOs Cortex-M architecture pull file.

ifneq ($(filter yes,$(call iseeopt, OSEE_ARCH_CORTEX_M)$(call iseeopt, OS_EE_ARCH_CORTEX_M)),)

OS_EE_PULL_MK_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_arch_cfg.mk
OS_EE_PULL_MK_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_arch_rules.mk
OS_EE_PULL_MK_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/compilers/gcc/ee_arch_compiler_gcc.mk
OS_EE_PULL_MK_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/compilers/bisheng/ee_arch_compiler_bisheng.mk
OS_EE_PULL_MK_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/compilers/ghs/ee_arch_compiler_ghs.mk

OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_conf.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_platform_types.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_arch_compiler_gcc.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_arch_override.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_get_kernel_and_core.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_hal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_hal_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_hal_internal_types.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/Os_MemMap.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_ipl_hal_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_irq.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_irq_asm.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_systick.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_swfrt.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_mp_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_spinlock_hal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_sema42.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_tp_hal_internal.h
# Select exactly one ISA MPU implementation and keep its public header
# basename unique in the flattened pulled include directory.
ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_S32K1XX), \
            $(call iseeopt, OSEE_ARCH_CORTEX_M_S32K1XX)), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ISA/nxp-s32k1xx/ee_cortex_m_mpu_internal.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ISA/nxp-s32k1xx/ee_cortex_m_mpu_internal.c
else ifeq ($(or $(call iseeopt, OS_EE_CORTEX_M_ARMV8_M), \
               $(call iseeopt, OSEE_CORTEX_M_ARMV8_M)), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ISA/armv8-m/ee_cortex_m_mpu_internal.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ISA/armv8-m/ee_cortex_m_mpu_internal.c
else
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ISA/armv7-m/ee_cortex_m_mpu_internal.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ISA/armv7-m/ee_cortex_m_mpu_internal.c
endif

OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_start.S
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_ctx.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_ctx_hal_internal.S
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_change_context.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_irq_asm.S
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_int.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_irqstub.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_system_timer.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_cstart.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_irq.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_swfrt.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_mp_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/ee_cortex_m_mc_hal_internal.c

ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_S32K1XX), \
            $(call iseeopt, OSEE_ARCH_CORTEX_M_S32K1XX)), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k1xx/ee_cortex_m_soc_override.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k1xx/ee_s32k1xx_soc.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k1xx/ee_mcu_irq.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k1xx/ee_ftm_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k1xx/ee_cortex_m_wdog_soc_internal.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k1xx/ee_cortex_m_soc_init.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k1xx/ee_ftm_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k1xx/ee_cortex_m_wdog_soc_internal.c
else ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_S32K3XX), \
               $(call iseeopt, OSEE_ARCH_CORTEX_M_S32K3XX)), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_cortex_m_soc_override.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_s32k3xx_soc.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_mcu_irq.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_stm_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_mc_me_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_mc_cgm_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_mc_rgm_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_mscm_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_sema42_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_cortex_m_mc_signal_soc_hal_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_cortex_m_mc_soc_internal.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_cortex_m_soc_init.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_stm_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_mc_me_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_mc_cgm_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_mc_rgm_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_mscm_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_sema42_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_cortex_m_mc_signal_soc_hal_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32k3xx/ee_cortex_m_mc_soc_internal.c
else ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_S32GXX), \
               $(call iseeopt, OSEE_ARCH_CORTEX_M_S32GXX)), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_cortex_m_soc_override.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_s32gxx_soc.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_mcu_irq.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_stm_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_mc_me_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_mc_cgm_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_mc_rgm_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_mscm_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_sema42_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_cortex_m_mc_signal_soc_hal_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_cortex_m_mc_soc_internal.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_cortex_m_soc_init.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_stm_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_mc_me_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_mc_cgm_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_mc_rgm_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_mscm_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_sema42_soc_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_cortex_m_mc_signal_soc_hal_internal.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/s32gxx/ee_cortex_m_mc_soc_internal.c
else ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_HI7XXX), \
               $(call iseeopt, OSEE_ARCH_CORTEX_M_HI7XXX)), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hi7xxx/ee_cortex_m_soc_override.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hi7xxx/ee_hi7xxx_soc.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hi7xxx/ee_cortex_m_stm.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hi7xxx/ee_mcu_irq.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hi7xxx/ee_cortex_m_soc_init.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hi7xxx/ee_cortex_m_stm.c
else ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_HC32F4XX), \
               $(call iseeopt, OSEE_ARCH_CORTEX_M_HC32F4XX)), yes)
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hc32f4xx/ee_cortex_m_soc_override.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hc32f4xx/ee_hc32f4xx_soc.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hc32f4xx/ee_cortex_m_tim_soc_internal.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hc32f4xx/ee_cortex_m_intc.h
OS_EE_PULL_INC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hc32f4xx/ee_mcu_irq.h
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hc32f4xx/ee_cortex_m_soc_init.c
OS_EE_PULL_SRC_FILES += $(ERIKA_FILES)/pkg/arch/cortex-m/soc/hc32f4xx/ee_cortex_m_tim_soc_internal.c
endif

endif # OSEE_ARCH_CORTEX_M
