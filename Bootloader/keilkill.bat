@echo off
rem Clean only Keil intermediates for this project. Keep scatter files and firmware.
pushd "%~dp0MDK-ARM" || exit /b 1
for %%F in (Test\*.o Test\*.obj Test\*.d Test\*.crf Test\*.lnp Test\*.dep Test\*.iex Test\Test.map Test\Test.htm Test\Test.build_log.htm startup_stm32f407xx.lst) do (
    if exist "%%F" del /q "%%F"
)
popd
exit /b 0
