@echo off
setlocal
set "VS="
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VS=%%i"
if not defined VS exit /b 2
call "%VS%\VC\Auxiliary\Build\vcvars32.bat" >nul
if errorlevel 1 exit /b 3
set "D=%~1\external"
set "Z=%D%\zydis"
set "Y=%Z%\dependencies\zycore"
set "ARGS=/nologo /MT /O2 /utf-8 /DZYDIS_STATIC_BUILD /DZYCORE_STATIC_BUILD"
if not exist core mkdir core
if not exist dis mkdir dis
if not exist plugin mkdir plugin
cl %ARGS% /std:c17 /I"%Y%\include" /c "%Y%\src\*.c" /Focore\ > native-c.log
if errorlevel 1 (type native-c.log & exit /b 4)
cl %ARGS% /std:c17 /I"%Y%\include" /I"%Z%\include" /I"%Z%\src" /c "%Z%\src\*.c" /Fodis\ >> native-c.log
if errorlevel 1 (type native-c.log & exit /b 4)
cl %ARGS% /std:c++latest /EHsc /MP4 /I"src" /I"src\resources" /I"%Y%\include" /I"%Z%\include" /I"%Z%\src" /I"%D%\mINI\src\mini" /I"%D%\safetyhook\include" /c "src\*.cpp" "%D%\safetyhook\src\*.cpp" /Foplugin\ > native-cpp.log
if errorlevel 1 (type native-cpp.log & exit /b 5)
rc /nologo /c 65001 /i "src\resources" /fo Version.res src\resources\version.rc
if errorlevel 1 exit /b 6
link /nologo /DLL /DYNAMICBASE /NXCOMPAT /Brepro /OPT:REF /OPT:ICF /OUT:RE5Fix.asi core\*.obj dis\*.obj plugin\*.obj Version.res user32.lib d3d9.lib
if errorlevel 1 exit /b 7
cl /nologo /MT /O2 /EHsc /std:c++latest /Isrc /I"%D%\mINI\src\mini" "%~dp0Sample.cpp" /Fo:..\sample.obj /Fe:..\re5-sample.exe /link core\*.obj dis\*.obj plugin\Resize.obj plugin\allocator.obj plugin\easy.obj plugin\inline_hook.obj plugin\mid_hook.obj plugin\os.windows.obj plugin\utility.obj plugin\vmt_hook.obj user32.lib d3d9.lib
exit /b %errorlevel%
