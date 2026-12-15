@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
set CL=/std:c++20 /utf-8 /EHsc /O2 /MT /W4 /DNOMINMAX /DWIN32_LEAN_AND_MEAN /I"C:\Users\PC\AppData\Local\Temp\claude\s\510067439653\scratchpad\vise_dl\sdk\VISE-Offline-Luau-0.1.0-windows-x64\include" /nologo
cl /WX /permissive- /DVISE_PLUGIN_BUILD /LD src\plugin.cpp ole32.lib user32.lib gdiplus.lib winmm.lib windowscodecs.lib /link /out:Glass.asi || exit /b 1
cl render_test.cpp ole32.lib gdiplus.lib winmm.lib || exit /b 2
cd build
..\render_test.exe || exit /b 3
cd ..
for %%a in (app watch store pad) do (
 cl %%a_test.cpp || exit /b 4
 %%a_test.exe || exit /b 5
)
dumpbin /nologo /imports /exports Glass.asi >imports.txt
