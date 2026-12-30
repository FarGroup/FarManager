@echo off
cd "%~dp0" || exit 1
if exist ..\build\lua rd /s /q ..\build\lua || exit 1
if not exist ..\build mkdir ..\build || exit 1
mkdir ..\build\lua || exit 1
cd ..\build\lua || exit 1

if not '%1'=='' goto :make

call :make luafar_manual.en   1252 "0x809 English (British)"
call :make luafar_manual.pl   1250 "0x415 Polish"
call :make macroapi_manual.ru 1251 "0x419 Russian"
call :make macroapi_manual.en 1252 "0x809 English (British)"
call :make macroapi_manual.pl 1250 "0x415 Polish"

goto :end

:make
mkdir %1
cd %1 || exit 1
python "%~dp0convert.py" "..\..\..\enc_lua\%1.tsu" utf-8-sig "%1.tsu" utf-8 -postprocess || exit 1
python "%~dp0lua\scripts\tp2hh.py" "%1.tsu" %3 "%~dp0lua\templates\api.tem" %2 . || exit 1
"%~dp0hh_compiler\hh_compiler.exe" %2 %1.hhp
if not exist %1.chm (
	echo "Error: %1.chm wasn't created!"
	exit 1
)
cd ..
goto :EOF

:end
exit 0
