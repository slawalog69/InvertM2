################################################################################
# Automatically-generated file. Do not edit!
################################################################################

SHELL = cmd.exe

# Each subdirectory must supply rules for building sources it contributes
src/%.obj: ../src/%.c $(GEN_OPTS) | $(GEN_FILES) $(GEN_MISC_FILES)
	@echo 'C2000 Compiler - building file: "$<"'
	"D:/TI/ccs2101/ccs/tools/compiler/ti-cgt-c2000_25.11.1.LTS/bin/cl2000" -v28 -ml -mt --float_support=fpu32 --include_path="D:/Inv7_5/Inv_prog/InvertM2" --include_path="D:/TI/ccs2101/ccs/tools/compiler/ti-cgt-c2000_25.11.1.LTS/include" --include_path="C:/ti/c2000/C2000Ware_26_01_00_00/device_support/f2806x/common/include" --include_path="C:/ti/c2000/C2000Ware_26_01_00_00/device_support/f2806x/headers/include" --include_path="D:/Inv7_5/Inv_prog/InvertM2/device" --define=DEBUG_W_OUT_CAN --define=DBG_W_OUT_ALARM -g --c99 --diag_warning=225 --diag_wrap=off --display_error_number --abi=coffabi --preproc_with_compile --preproc_dependency="src/$(basename $(<F)).d_raw" --obj_directory="src" $(GEN_OPTS__FLAG) "$<"
	@echo 'Finished building: "$<"'
	@echo ' '


