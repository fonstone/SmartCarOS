# SmartCarOs Cortex-M BiSheng compiler configuration.
ifndef OSEE_CORTEX_M_CC
OSEE_CORTEX_M_CC ?= bisheng
endif
ifndef OSEE_CORTEX_M_MCPU
OSEE_CORTEX_M_MCPU ?= cortex-m4
endif
ifndef OSEE_CORTEX_M_FLOAT_ABI
OSEE_CORTEX_M_FLOAT_ABI ?= soft
endif

EE_CC    ?= $(OSEE_CORTEX_M_CC)
OS_EE_AS ?= $(OSEE_CORTEX_M_CC)
OPT_CC   += -mcpu=$(OSEE_CORTEX_M_MCPU) -mthumb -mfloat-abi=$(OSEE_CORTEX_M_FLOAT_ABI)
OS_EE_AS_OPT += -mcpu=$(OSEE_CORTEX_M_MCPU) -mthumb
OPT_LINK += -mcpu=$(OSEE_CORTEX_M_MCPU) -mthumb
