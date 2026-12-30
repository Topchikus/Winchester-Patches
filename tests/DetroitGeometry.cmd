@echo off
setlocal
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 2
set "SRC=%~dp0..\modules\detroit\engine\src"
cl /nologo /std:c++20 /utf-8 /DNOMINMAX /EHsc /O2 /Gy /MT "%~dp0DetroitGeometry.cpp" "%SRC%\hud_fix.cpp" "%SRC%\util.cpp" "%SRC%\log.cpp" /Fe:Geometry.exe /link /OPT:REF user32.lib
if errorlevel 1 exit /b 3
Geometry.exe
exit /b %errorlevel%
