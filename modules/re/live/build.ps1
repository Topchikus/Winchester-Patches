param([string]$Source)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..\..").Path
$dir=Join-Path $root 'obj\re5live'
New-Item -ItemType Directory -Force $dir|Out-Null
if(!$Source){
    $Source=Join-Path $root 'obj\upstream-re5'
    if(!(Test-Path -LiteralPath $Source)){
        git clone --branch 1.0.5 --depth 1 --recurse-submodules https://codeberg.org/Lyall/RE5Fix.git $Source
        if($LASTEXITCODE){throw 'Cannot download RE5Fix 1.0.5 sources'}
    }
}
$Source=(Resolve-Path $Source).Path
if((git -C $Source rev-parse HEAD) -ne '605b2b707524a6e3ebcb24229eceeeff0b3385ca' -or
   (git -C $Source status --porcelain --untracked-files=normal) -or
   (git -C $Source submodule status --recursive|Where-Object {$_[0] -ne ' '})){throw 'Use a clean RE5Fix 1.0.5 checkout with pinned submodules'}
Push-Location $dir
try{
    New-Item -ItemType Directory -Force src|Out-Null
    Copy-Item "$Source\src\*" src -Recurse -Force
    Copy-Item "$PSScriptRoot\Live.h" src -Force
    Copy-Item "$PSScriptRoot\Resize.cpp" src -Force
    Copy-Item "$root\native\Check.h" src -Force
    Copy-Item "$root\native\FrameStream.h" src -Force
    $build=(Get-Content "$PSScriptRoot\..\module.json" -Encoding UTF8 -Raw|ConvertFrom-Json).hash
    if($build -notmatch '^[A-F0-9]{64}$'){throw 'Invalid target hash'}
    $entry=Get-Content 'src\dllmain.cpp' -Raw -Encoding utf8
    $entry=$entry.Replace('#include "config.h"',"#include `"config.h`"`n#include `"Check.h`"")
    $entry=$entry.Replace('Logger::Init();',('if(!matchesFile(ExePath().c_str(),L"'+$build+'"))return 0; Logger::Init();'))
    if(!$entry.Contains('matchesFile(ExePath()')){throw 'Wrong entry point'}
    [IO.File]::WriteAllText("$dir\src\dllmain.cpp",$entry)
    $s=Get-Content 'src\config.h' -Raw -Encoding utf8
    $s=$s.Replace('#include <ini.h>',"#include <ini.h>`n#include `"Live.h`"")
    $s=$s.Replace('operator T() const { return m_value; }','operator T() const { return Get(); }')
    $s=$s.Replace('T Get() const { return m_value; }',@'
T Get() const {
            if constexpr (std::is_same_v<T,float>){
                if(m_section=="Gameplay FOV")return WinchesterDisplay::Fov(m_value);
                if(m_section=="Framerate Cap")return WinchesterDisplay::Fps(m_value);
            }
            return m_value;
        }
'@)
    if(!$s.Contains('WinchesterDisplay::Fov') -or !$s.Contains('return Get();')){throw 'Wrong config header'}
    [IO.File]::WriteAllText("$dir\src\config.h",$s)
    $cfg=(Get-Content 'src\config.cpp' -Raw -Encoding utf8).Replace('item->Parse(ini);',"item->Parse(ini);`n        WinchesterDisplay::Start(); WinchesterDisplay::InstallVideo();")
    if(!$cfg.Contains('WinchesterDisplay::Start();')){throw 'Wrong config reader'}
    [IO.File]::WriteAllText("$dir\src\config.cpp",$cfg)
    $meta=(Get-Content 'src\resources\version.h' -Raw -Encoding utf8).Replace('FIX_NAME " ASI Plugin"','FIX_NAME " + Winchester display settings"')
    [IO.File]::WriteAllText("$dir\src\resources\version.h",$meta)
    & "$PSScriptRoot\compile.cmd" $Source
    if($LASTEXITCODE){throw "Live adapter compilation failed $LASTEXITCODE"}
}finally{Pop-Location}
