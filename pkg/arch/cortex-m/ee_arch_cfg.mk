# SmartCarOs Cortex-M architecture source configuration.

ifneq ($(filter yes,$(call iseeopt, OSEE_ARCH_CORTEX_M)$(call iseeopt, OS_EE_ARCH_CORTEX_M)),)

EE_SRCS += ee_cortex_m_cstart.c
EE_SRCS += ee_cortex_m_ctx.c
EE_SRCS += ee_cortex_m_change_context.c
EE_SRCS += ee_cortex_m_int.c
EE_SRCS += ee_cortex_m_irq.c
EE_SRCS += ee_cortex_m_irqstub.c
EE_SRCS += ee_cortex_m_swfrt.c
EE_SRCS += ee_cortex_m_system_timer.c
EE_SRCS += ee_cortex_m_mp_internal.c
EE_SRCS += ee_cortex_m_mc_hal_internal.c

ifneq ($(call iseeopt, OSEE_SINGLECORE), yes)
EE_SRCS += ee_cortex_m_mc_hal_internal.c
endif

EE_SRCS += ee_cortex_m_start.S
EE_SRCS += ee_cortex_m_ctx_hal_internal.S
EE_SRCS += ee_cortex_m_irq_asm.S

ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_S32K1XX), \
            $(call iseeopt, OSEE_ARCH_CORTEX_M_S32K1XX)), yes)
EE_SRCS += ee_cortex_m_soc_init.c
EE_SRCS += ee_ftm_soc_internal.c
EE_SRCS += ee_cortex_m_wdog_soc_internal.c
else ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_S32K3XX), \
               $(call iseeopt, OSEE_ARCH_CORTEX_M_S32K3XX)), yes)
EE_SRCS += ee_cortex_m_soc_init.c
EE_SRCS += ee_stm_soc_internal.c
EE_SRCS += ee_mc_me_soc_internal.c
EE_SRCS += ee_mc_cgm_soc_internal.c
EE_SRCS += ee_mc_rgm_soc_internal.c
EE_SRCS += ee_mscm_soc_internal.c
EE_SRCS += ee_sema42_soc_internal.c
EE_SRCS += ee_cortex_m_mc_signal_soc_hal_internal.c
EE_SRCS += ee_cortex_m_mc_soc_internal.c
else ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_S32GXX), \
               $(call iseeopt, OSEE_ARCH_CORTEX_M_S32GXX)), yes)
EE_SRCS += ee_cortex_m_soc_init.c
EE_SRCS += ee_stm_soc_internal.c
EE_SRCS += ee_mc_me_soc_internal.c
EE_SRCS += ee_mc_cgm_soc_internal.c
EE_SRCS += ee_mc_rgm_soc_internal.c
EE_SRCS += ee_mscm_soc_internal.c
EE_SRCS += ee_sema42_soc_internal.c
EE_SRCS += ee_cortex_m_mc_signal_soc_hal_internal.c
EE_SRCS += ee_cortex_m_mc_soc_internal.c
else ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_HI7XXX), \
               $(call iseeopt, OSEE_ARCH_CORTEX_M_HI7XXX)), yes)
EE_SRCS += ee_cortex_m_soc_init.c
EE_SRCS += ee_cortex_m_stm.c
else ifeq ($(or $(call iseeopt, OS_EE_ARCH_CORTEX_M_HC32F4XX), \
               $(call iseeopt, OSEE_ARCH_CORTEX_M_HC32F4XX)), yes)
EE_SRCS += ee_cortex_m_soc_init.c
EE_SRCS += ee_cortex_m_tim_soc_internal.c
endif

ifeq ($(call iseeopt, OSEE_API_DYNAMIC), yes)
EE_SRCS += ee_std_hal_init.c
endif

endif # OSEE_ARCH_CORTEX_M
