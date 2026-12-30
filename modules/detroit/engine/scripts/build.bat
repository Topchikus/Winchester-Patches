@echo off
rem Builds Detroit: Become Human Enhanced (vulkan-1.dll proxy) with Visual Studio + Ninja.
setlocal
set "ROOT=%~dp0.."
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSINSTALL=%%i"
if not defined VSINSTALL (
  echo Visual Studio with the C++ toolchain was not found.
  exit /b 1
)
call "%VSINSTALL%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
set "PATH=%VSINSTALL%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VSINSTALL%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
set "OUTPUT=%ROOT%\..\..\..\obj\detroit"
cmake -S "%ROOT%" -B "%OUTPUT%" -G Ninja -DCMAKE_BUILD_TYPE=Release
if errorlevel 1 exit /b 1
cmake --build "%OUTPUT%" --config Release --parallel 4 --clean-first
if errorlevel 1 exit /b 1
cl /nologo /std:c++20 /EHsc /O2 /MT /I"%ROOT%\..\..\..\native" "%ROOT%\..\..\..\tests\FrameSample.cpp" /Fo:"%OUTPUT%\sample.obj" /Fe:"%OUTPUT%\frame-sample.exe"
if errorlevel 1 exit /b 1
echo Built: %OUTPUT%\vulkan-1.dll
endlocal
