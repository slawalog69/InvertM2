################################################################################
# Automatically-generated file. Do not edit!
################################################################################

SHELL = cmd.exe

CG_TOOL_ROOT := D:/TI/ccs2101/ccs/tools/compiler/ti-cgt-c2000_25.11.1.LTS

GEN_OPTS__FLAG := 
GEN_CMDS__FLAG := 

ORDERED_OBJS += \
"./device/F2806x_Adc.obj" \
"./device/F2806x_CodeStartBranch.obj" \
"./device/F2806x_DefaultIsr.obj" \
"./device/F2806x_GlobalVariableDefs.obj" \
"./device/F2806x_PieCtrl.obj" \
"./device/F2806x_PieVect.obj" \
"./device/F2806x_SysCtrl.obj" \
"./device/F2806x_usDelay.obj" \
"./src/can.obj" \
"./src/foc.obj" \
"./src/isr.obj" \
"./src/main.obj" \
"./src/state.obj" \
"./src/tables.obj" \
"../cmd/28062_RAM_lnk.cmd" \
"../device/F2806x_Headers_nonBIOS.cmd" \
$(GEN_CMDS__FLAG) \
-llibc.a \

-include ../makefile.init

RM := DEL /F
RMDIR := RMDIR /S/Q

# All of the sources participating in the build are defined here
-include sources.mk
-include cmd/subdir_vars.mk
-include device/subdir_vars.mk
-include src/subdir_vars.mk
-include cmd/subdir_rules.mk
-include device/subdir_rules.mk
-include src/subdir_rules.mk
-include objects.mk

ifneq ($(MAKECMDGOALS),clean)
ifneq ($(strip $(C55_DEPS)),)
-include $(C55_DEPS)
endif
ifneq ($(strip $(C_UPPER_DEPS)),)
-include $(C_UPPER_DEPS)
endif
ifneq ($(strip $(S67_DEPS)),)
-include $(S67_DEPS)
endif
ifneq ($(strip $(S62_DEPS)),)
-include $(S62_DEPS)
endif
ifneq ($(strip $(S_DEPS)),)
-include $(S_DEPS)
endif
ifneq ($(strip $(OPT_DEPS)),)
-include $(OPT_DEPS)
endif
ifneq ($(strip $(C??_DEPS)),)
-include $(C??_DEPS)
endif
ifneq ($(strip $(ASM_UPPER_DEPS)),)
-include $(ASM_UPPER_DEPS)
endif
ifneq ($(strip $(S??_DEPS)),)
-include $(S??_DEPS)
endif
ifneq ($(strip $(C64_DEPS)),)
-include $(C64_DEPS)
endif
ifneq ($(strip $(CXX_DEPS)),)
-include $(CXX_DEPS)
endif
ifneq ($(strip $(S64_DEPS)),)
-include $(S64_DEPS)
endif
ifneq ($(strip $(CLA_DEPS)),)
-include $(CLA_DEPS)
endif
ifneq ($(strip $(S55_DEPS)),)
-include $(S55_DEPS)
endif
ifneq ($(strip $(SV7A_DEPS)),)
-include $(SV7A_DEPS)
endif
ifneq ($(strip $(C62_DEPS)),)
-include $(C62_DEPS)
endif
ifneq ($(strip $(C67_DEPS)),)
-include $(C67_DEPS)
endif
ifneq ($(strip $(K_DEPS)),)
-include $(K_DEPS)
endif
ifneq ($(strip $(C_DEPS)),)
-include $(C_DEPS)
endif
ifneq ($(strip $(CC_DEPS)),)
-include $(CC_DEPS)
endif
ifneq ($(strip $(C++_DEPS)),)
-include $(C++_DEPS)
endif
ifneq ($(strip $(C43_DEPS)),)
-include $(C43_DEPS)
endif
ifneq ($(strip $(S43_DEPS)),)
-include $(S43_DEPS)
endif
ifneq ($(strip $(ASM_DEPS)),)
-include $(ASM_DEPS)
endif
ifneq ($(strip $(S_UPPER_DEPS)),)
-include $(S_UPPER_DEPS)
endif
ifneq ($(strip $(CPP_DEPS)),)
-include $(CPP_DEPS)
endif
ifneq ($(strip $(SA_DEPS)),)
-include $(SA_DEPS)
endif
endif

-include ../makefile.defs

# Add inputs and outputs from these tool invocations to the build variables 
EXE_OUTPUTS += \
InvertM2.out 

EXE_OUTPUTS__QUOTED += \
"InvertM2.out" 


# All Target
all: $(OBJS) $(CMD_SRCS) $(GEN_CMDS)
	@$(MAKE) --no-print-directory -Onone "InvertM2.out"

# Tool invocations
InvertM2.out: $(OBJS) $(CMD_SRCS) $(GEN_CMDS)
	@echo 'C2000 Linker - building target: "$@"'
	"D:/TI/ccs2101/ccs/tools/compiler/ti-cgt-c2000_25.11.1.LTS/bin/cl2000" -v28 -ml -mt --float_support=fpu32 --define=DEBUG_W_OUT_CAN --define=DBG_W_OUT_ALARM -g --c99 --diag_warning=225 --diag_wrap=off --display_error_number --abi=coffabi -z -m"InvertM2.map" --stack_size=0x400 --warn_sections -i"D:/TI/ccs2101/ccs/tools/compiler/ti-cgt-c2000_25.11.1.LTS/lib" -i"D:/TI/ccs2101/ccs/tools/compiler/ti-cgt-c2000_25.11.1.LTS/include" -i"C:/ti/ccs2101/ccs/tools/compiler/ti-cgt-c2000_25.11.1.LTS/lib/rts2800_fpu32_eabi.lib" --reread_libs --diag_suppress=--diag_suppress=10063-D --diag_wrap=off --display_error_number --xml_link_info="InvertM2_linkInfo.xml" --entry_point=_code_start --rom_model -o "InvertM2.out" $(ORDERED_OBJS)
	@echo 'Finished building target: "$@"'
	@echo ' '

# Other Targets
clean:
	-$(RM) $(EXE_OUTPUTS__QUOTED)
	-$(RM) "device\F2806x_Adc.obj" "device\F2806x_CodeStartBranch.obj" "device\F2806x_DefaultIsr.obj" "device\F2806x_GlobalVariableDefs.obj" "device\F2806x_PieCtrl.obj" "device\F2806x_PieVect.obj" "device\F2806x_SysCtrl.obj" "device\F2806x_usDelay.obj" "src\can.obj" "src\foc.obj" "src\isr.obj" "src\main.obj" "src\state.obj" "src\tables.obj" 
	-$(RM) "device\F2806x_Adc.d" "device\F2806x_DefaultIsr.d" "device\F2806x_GlobalVariableDefs.d" "device\F2806x_PieCtrl.d" "device\F2806x_PieVect.d" "device\F2806x_SysCtrl.d" "src\can.d" "src\foc.d" "src\isr.d" "src\main.d" "src\state.d" "src\tables.d" 
	-$(RM) "device\F2806x_CodeStartBranch.d" "device\F2806x_usDelay.d" 
	-@echo ' '

.PHONY: all clean dependents
.SECONDARY:

-include ../makefile.targets

