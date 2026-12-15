# SmartCarOs Cortex-M Green Hills compiler configuration.
ifndef OSEE_CORTEX_M_CC
OSEE_CORTEX_M_CC ?= ccarm
endif
ifndef OSEE_CORTEX_M_MCPU
OSEE_CORTEX_M_MCPU ?= cortex-m4
endif

EE_CC    ?= $(OSEE_CORTEX_M_CC)
OS_EE_AS ?= $(OSEE_CORTEX_M_CC)
OPT_CC   += -cpu=$(OSEE_CORTEX_M_MCPU) -thumb
OPT_LINK += -cpu=$(OSEE_CORTEX_M_MCPU) -thumb
