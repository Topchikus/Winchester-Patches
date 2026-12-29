@echo off
setlocal
set "VS="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS exit /b 2
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 3
set "PATH=%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%VS%\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja;%PATH%"
cmake -S ds-src -B ds-build -G Ninja -DCMAKE_BUILD_TYPE=Release -DDS2FIX_FETCH_DXVK=OFF -DDS2FIX_BUILD_TESTS=OFF -DDS2FIX_BUILD_TOOLS=OFF
if errorlevel 1 exit /b 4
cmake --build ds-build --target DS2Fix --parallel 5
if errorlevel 1 exit /b 5
cl /nologo /MT /O2 /EHsc /utf-8 /std:c++latest /Ids-src\src "%~dp0Sample.cpp" /Fo:ds2-sample.obj /Fe:ds2-sample.exe
exit /b %errorlevel%
