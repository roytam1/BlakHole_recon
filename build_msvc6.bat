@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\VC98\Bin\VCVARS32.BAT"
cl /nologo /W3 /O2 /D "WIN32" /Fe:arccomp.exe src\arccomp.c src\bh_util.c
if errorlevel 1 exit /b 1
cl /nologo /W3 /O2 /D "WIN32" /Fe:arcext.exe src\arcext.c src\bh_util.c
if errorlevel 1 exit /b 1
del /q arccomp.obj arcext.obj bh_util.obj 2>nul
