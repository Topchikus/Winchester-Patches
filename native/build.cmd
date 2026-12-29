@echo off
setlocal
set "VS="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS exit /b 2
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 3
fxc /nologo /T ps_3_0 /E main /Fo Look.cso "%~dp0Look.hlsl"
if errorlevel 1 exit /b 5
rc /nologo /i "%CD%" /i "%~dp0..\assets" /fo Bay.res "%~dp0Bay.rc"
if errorlevel 1 exit /b 4
cl /nologo /std:c++17 /EHsc /MT /O2 /W3 /LD "%~dp0Bay.cpp" Bay.res user32.lib /link /DEF:"%~dp0Bay.def" /OUT:d3d9.dll /DYNAMICBASE /NXCOMPAT /Brepro
exit /b %errorlevel%
