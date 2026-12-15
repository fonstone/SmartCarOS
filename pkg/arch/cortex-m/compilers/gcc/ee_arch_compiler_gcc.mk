# SmartCarOs Cortex-M GCC toolchain configuration.
ifndef OSEE_CORTEX_M_CC
OSEE_CORTEX_M_CC ?= arm-none-eabi-gcc
endif
ifndef OSEE_CORTEX_M_AR
OSEE_CORTEX_M_AR ?= arm-none-eabi-ar
endif
ifndef OSEE_CORTEX_M_OBJCOPY
OSEE_CORTEX_M_OBJCOPY ?= arm-none-eabi-objcopy
endif
ifndef OSEE_CORTEX_M_OBJDUMP
OSEE_CORTEX_M_OBJDUMP ?= arm-none-eabi-objdump
endif
ifndef OSEE_CORTEX_M_SIZE
OSEE_CORTEX_M_SIZE ?= arm-none-eabi-size
endif

ifndef OSEE_CORTEX_M_MCPU
OSEE_CORTEX_M_MCPU ?= cortex-m4
endif
ifndef OSEE_CORTEX_M_FLOAT_ABI
OSEE_CORTEX_M_FLOAT_ABI ?= soft
endif

EE_CC        ?= $(OSEE_CORTEX_M_CC)
OS_EE_AS     ?= $(OSEE_CORTEX_M_CC)
EE_CXX       ?= $(OSEE_CORTEX_M_CC)
OS_EE_AR     ?= $(OSEE_CORTEX_M_AR)
EE_OBJCOPY   ?= $(OSEE_CORTEX_M_OBJCOPY)
EE_OBJDUMP   ?= $(OSEE_CORTEX_M_OBJDUMP)
EE_SIZE      ?= $(OSEE_CORTEX_M_SIZE)

OPT_CC += -mcpu=$(OSEE_CORTEX_M_MCPU) -mthumb -mfloat-abi=$(OSEE_CORTEX_M_FLOAT_ABI)
OPT_CC += -ffunction-sections -fdata-sections -fno-common
OS_EE_AS_OPT += -mcpu=$(OSEE_CORTEX_M_MCPU) -mthumb
OPT_LINK += -mcpu=$(OSEE_CORTEX_M_MCPU) -mthumb -Wl,--gc-sections
