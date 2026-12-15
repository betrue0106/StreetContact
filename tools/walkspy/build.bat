@echo off
rem Compile tools\walkspy\WalkSpy.asi (outil de diagnostic, hors du mod).
setlocal
set "VISE_SDK=%~dp0..\..\sdk\VISE-Offline-Luau-0.1.0-windows-x64\include"
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%~dp0"
if not exist build mkdir build
cd build
cl /std:c++20 /utf-8 /EHsc /O2 /MT /W4 /WX /permissive- /DNOMINMAX /DWIN32_LEAN_AND_MEAN /DVISE_PLUGIN_BUILD /I"%VISE_SDK%" /nologo /LD ..\walkspy.cpp /link /out:WalkSpy.asi || exit /b 2
echo OK : tools\walkspy\build\WalkSpy.asi
