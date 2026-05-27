################################################################################
# Automatically-generated file. Do not edit!
################################################################################

SHELL = cmd.exe

CG_TOOL_ROOT := C:/ti/ccs1120/ccs/tools/compiler/ti-cgt-c2000_21.6.0.LTS

GEN_OPTS__FLAG := 
GEN_CMDS__FLAG := 

ORDERED_OBJS += \
"./lib/F2802x_GlobalVariableDefs.obj" \
"./lib/f2802x_adc.obj" \
"./lib/f2802x_codestartbranch.obj" \
"./lib/f2802x_cputimers.obj" \
"./lib/f2802x_defaultisr.obj" \
"./lib/f2802x_gpio.obj" \
"./lib/f2802x_piectrl.obj" \
"./lib/f2802x_pievect.obj" \
"./lib/f2802x_sysctrl.obj" \
"./lib/f2802x_usdelay.obj" \
"./user/key.obj" \
"./user/lcd1602.obj" \
"./user/main.obj" \
"./user/motor.obj" \
"../28027_RAM_lnk2.cmd" \
"../cmd/F2802x_Headers_nonBIOS.cmd" \
$(GEN_CMDS__FLAG) \
-llibc.a \

-include ../makefile.init

RM := DEL /F
RMDIR := RMDIR /S/Q

# All of the sources participating in the build are defined here
-include sources.mk
-include subdir_vars.mk
-include cmd/subdir_vars.mk
-include lib/subdir_vars.mk
-include user/subdir_vars.mk
-include subdir_rules.mk
-include cmd/subdir_rules.mk
-include lib/subdir_rules.mk
-include user/subdir_rules.mk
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
ifneq ($(strip $(INO_DEPS)),)
-include $(INO_DEPS)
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
ifneq ($(strip $(PDE_DEPS)),)
-include $(PDE_DEPS)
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
motor_cotorl.cof \

EXE_OUTPUTS__QUOTED += \
"motor_cotorl.cof" \

BIN_OUTPUTS += \
motor_cotorl.hex \

BIN_OUTPUTS__QUOTED += \
"motor_cotorl.hex" \


# All Target
all: $(OBJS) $(CMD_SRCS) $(GEN_CMDS)
	@$(MAKE) --no-print-directory -Onone "motor_cotorl.cof"

# Tool invocations
motor_cotorl.cof: $(OBJS) $(CMD_SRCS) $(GEN_CMDS)
	@echo 'Building target: "$@"'
	@echo 'Invoking: C2000 Linker'
	"C:/ti/ccs1120/ccs/tools/compiler/ti-cgt-c2000_21.6.0.LTS/bin/cl2000" -v28 -ml -mt --advice:performance=all -g --diag_warning=225 --diag_wrap=off --display_error_number --abi=coffabi -z -m"motor_cotorl.map" --stack_size=0x300 --warn_sections -i"C:/ti/ccs1120/ccs/tools/compiler/ti-cgt-c2000_21.6.0.LTS/lib" --reread_libs --diag_wrap=off --display_error_number --xml_link_info="motor_cotorl_linkInfo.xml" --rom_model -o "motor_cotorl.cof" $(ORDERED_OBJS)
	@echo 'Finished building target: "$@"'
	@echo ' '

motor_cotorl.hex: $(EXE_OUTPUTS)
	@echo 'Building secondary target: "$@"'
	@echo 'Invoking: C2000 Hex Utility'
	"C:/ti/ccs1120/ccs/tools/compiler/ti-cgt-c2000_21.6.0.LTS/bin/hex2000" --diag_wrap=off -o "motor_cotorl.hex" $(EXE_OUTPUTS__QUOTED)
	@echo 'Finished building secondary target: "$@"'
	@echo ' '

# Other Targets
clean:
	-$(RM) $(BIN_OUTPUTS__QUOTED)$(EXE_OUTPUTS__QUOTED)
	-$(RM) "lib\F2802x_GlobalVariableDefs.obj" "lib\f2802x_adc.obj" "lib\f2802x_codestartbranch.obj" "lib\f2802x_cputimers.obj" "lib\f2802x_defaultisr.obj" "lib\f2802x_gpio.obj" "lib\f2802x_piectrl.obj" "lib\f2802x_pievect.obj" "lib\f2802x_sysctrl.obj" "lib\f2802x_usdelay.obj" "user\key.obj" "user\lcd1602.obj" "user\main.obj" "user\motor.obj" 
	-$(RM) "lib\F2802x_GlobalVariableDefs.d" "lib\f2802x_adc.d" "lib\f2802x_cputimers.d" "lib\f2802x_defaultisr.d" "lib\f2802x_gpio.d" "lib\f2802x_piectrl.d" "lib\f2802x_pievect.d" "lib\f2802x_sysctrl.d" "user\key.d" "user\lcd1602.d" "user\main.d" "user\motor.d" 
	-$(RM) "lib\f2802x_codestartbranch.d" "lib\f2802x_usdelay.d" 
	-@echo 'Finished clean'
	-@echo ' '

.PHONY: all clean dependents
.SECONDARY:

-include ../makefile.targets

