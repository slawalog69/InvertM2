@echo off
rem ============================================================================
rem build.bat — сборка прошивки InvertM2 (TMS320F28062) из командной строки.
rem Тот же результат, что Build Project в CCS 21 (cl2000 v25.11.1.LTS).
rem Результат: build\InvertM2.out (+ карта build\InvertM2.map)
rem ============================================================================
setlocal
set CGT=D:/TI/ccs2101/ccs/tools/compiler/ti-cgt-c2000_25.11.1.LTS
set PRJ=%~dp0
cd /d "%PRJ%"

if not exist build mkdir build

echo === Компиляция ===
"%CGT%\bin\cl2000.exe" -v28 -ml -mt --float_support=fpu32 --abi=coffabi --c99 -g ^
  --diag_warning=225 --display_error_number --preproc_with_compile ^
  --obj_directory=build -I. -Isrc -Idevice -I"%CGT%\include" ^
  -c src\main.c src\foc.c src\isr.c src\can.c src\state.c src\tables.c ^
     device\F2806x_GlobalVariableDefs.c device\F2806x_SysCtrl.c device\F2806x_Adc.c ^
     device\F2806x_PieCtrl.c device\F2806x_PieVect.c device\F2806x_DefaultIsr.c ^
     device\F2806x_usDelay.asm device\F2806x_CodeStartBranch.asm
if errorlevel 1 goto :fail

echo === Линковка ===
"%CGT%\bin\cl2000.exe" -z -o build\InvertM2.out -m build\InvertM2.map ^
  --entry_point=code_start --stack_size=0x400 --warn_sections --display_error_number ^
  cmd\28062_app.cmd device\F2806x_Headers_nonBIOS.cmd ^
  build\main.obj build\foc.obj build\isr.obj build\can.obj build\state.obj build\tables.obj ^
  build\F2806x_GlobalVariableDefs.obj build\F2806x_SysCtrl.obj build\F2806x_Adc.obj ^
  build\F2806x_PieCtrl.obj build\F2806x_PieVect.obj build\F2806x_DefaultIsr.obj ^
  build\F2806x_usDelay.obj build\F2806x_CodeStartBranch.obj ^
  "%CGT%\lib\rts2800_fpu32.lib"
if errorlevel 1 goto :fail

echo.
echo === Готово: build\InvertM2.out ===
exit /b 0

:fail
echo.
echo === ОШИБКА СБОРКИ ===
exit /b 1
