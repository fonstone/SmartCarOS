# SmartCarOs Cortex-M architecture build rules.

COMPUTED_ALLINCPATH := $(ALLINCPATH)
COMPUTED_OPT_LINK := $(OPT_LINK)
OS_EE_COMP_AS_OPT := $(OS_EE_AS_OPT)
OS_EE_COMP_AR_OPT := $(OS_EE_AR_OPT)
COMPUTED_OPT_CC := $(OPT_CC)
COMPUTED_OPT_CXX := $(OPT_CXX)

SOURCEFILE = $(call native_path,$<)
TARGETFILE = $(call native_path,$@)

ifeq ($(call iseeopt, OS_EE_BUILD), yes)
all:: $(TARGET)
	@echo "**************************************************"
	@echo "* SmartCarOs Cortex-M library built successfully *"
	@echo "**************************************************"
else
all:: $(TARGET)
	@echo "**************************************************"
	@echo "* SmartCarOs Cortex-M image built successfully  *"
	@echo "**************************************************"
endif

clean::
	@-rm -rf *.a *.map *.elf *.bin *.hex $(OS_EE_OBJ_DIR) $(OS_EE_LIB_DIR)

$(TARGET_NAME).elf: $(OBJS) $(LIBDEP)
	$(VERBOSE_PRINTLD) $(EE_LINK) $(COMPUTED_OPT_LINK) $(OBJS) -o $(TARGETFILE) $(OPT_LIBS)
	$(QUIET)$(EE_SIZE) $(TARGETFILE)

$(TARGET_NAME).bin: $(TARGET_NAME).elf
	$(EE_OBJCOPY) -O binary $< $@

$(TARGET_NAME).hex: $(TARGET_NAME).elf
	$(EE_OBJCOPY) -O ihex $< $@

$(OS_EE_OBJ_DIR)/%.S.o: %.S
	$(OS_EE_VERBOSE_PRINTAS) $(OS_EE_AS) $(OS_EE_DEFS_AS) $(COMPUTED_ALLINCPATH) \
	$(OS_EE_COMP_AS_OPT) -o $(TARGETFILE) $(SOURCEFILE)

$(OS_EE_OBJ_DIR)/%.c.o: %.c
	$(VERBOSE_PRINTCC) $(EE_CC) $(OS_EE_DEFS_CC) $(COMPUTED_ALLINCPATH) \
	$(COMPUTED_OPT_CC) -o $(TARGETFILE) $(SOURCEFILE)

$(OS_EE_OBJ_DIR)/%.cpp.o: %.cpp
	$(VERBOSE_PRINTCXX) $(EE_CXX) $(OS_EE_DEFS_CXX) $(COMPUTED_ALLINCPATH) \
	$(COMPUTED_OPT_CXX) -o $(TARGETFILE) $(SOURCEFILE)

ifeq ($(call iseeopt, OS_EE_BUILD), yes)
$(OS_EE_LIB_DIR)/$(ERIKALIB): $(LIBEEOBJS)
	$(OS_EE_VERBOSE_PRINTAR) $(OS_EE_AR) $(OS_EE_COMP_AR_OPT) $@ $^
else
$(OS_EE_LIB_BASE_DIR)/$(ERIKALIB):
	@$(MAKE) -C $(OS_EE_BASE_DIR) all
endif
