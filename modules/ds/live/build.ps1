param([string]$Source)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot\..\..\..").Path
$dir=Join-Path $root 'obj'
New-Item -ItemType Directory -Force "$dir\ds-src"|Out-Null
if(!$Source){
 $Source=Join-Path $dir 'upstream-ds'
 if(!(Test-Path -LiteralPath $Source)){
  git clone --branch v1.1.0 --depth 1 https://github.com/Salijoghli/DS2Fix.git $Source
  if($LASTEXITCODE){throw 'Cannot download DS2Fix sources'}
 }
}
$Source=(Resolve-Path $Source).Path
if((git -C $Source rev-parse HEAD) -ne '2526f0bf443f34c96e15c0fed5173bc8cf6c1975' -or
   (git -C $Source status --porcelain --untracked-files=normal)){throw 'Use a clean DS2Fix v1.1.0 checkout'}
Push-Location $dir
try{
 foreach($p in 'src','cmake','tools','dxvk.conf','CMakeLists.txt','DS2Fix.ini'){
  Copy-Item -LiteralPath (Join-Path $Source $p) -Destination ds-src -Recurse -Force
 }
 $version=Get-Content 'ds-src\tools\version.cmake' -Raw
 $version=$version.Replace('string(TIMESTAMP D',"set(V `"v1.1.0-Winchester`")`nset(C `"2526f0b`")`nset(N `"v1.1.0`")`nstring(TIMESTAMP D")
 [IO.File]::WriteAllText("$dir\ds-src\tools\version.cmake",$version)
 $file="$dir\ds-src\src\dllmain.cpp"
 $src=Get-Content -LiteralPath $file -Encoding utf8 -Raw
 if(!$src.Contains('diag::Install(g_dir);')){throw 'Wrong DS2Fix entry'}
 $src=$src.Replace('diag::Install(g_dir);','diag::Install(g_dir); WinchesterDS::Install();')
 [IO.File]::WriteAllText($file,"namespace WinchesterDS { void Install(); }`n"+$src)
 Copy-Item "$PSScriptRoot\WinchesterDS.cpp" ds-src\src -Force
 Copy-Item "$root\native\FrameStream.h" ds-src\src -Force
 $present="$dir\ds-src\src\d3d9hook.cpp"
 $text=Get-Content $present -Raw -Encoding utf8
 $anchor='HRESULT hr = g_Present(device, src, dst, wnd, dirty);'
 if(!$text.Contains($anchor)){throw 'Unknown DS2 presentation routine'}
 $body=$text.Replace($anchor,$anchor+' if(hr==D3D_OK){unsigned width=0,height=0; d3d9hook::BackBufferSize(width,height); WinchesterFrames::Present(width,height);}')
 [IO.File]::WriteAllText($present,"#include `"FrameStream.h`"`n"+$body)
 $res="$dir\ds-src\src\fixes\resolution.cpp"
 $code=Get-Content -LiteralPath $res -Encoding utf8 -Raw
 if(!$code.Contains('i.available = g_setResAddr != 0;')){throw 'Wrong DS2Fix resolution status'}
 [IO.File]::WriteAllText($res,$code.Replace('i.available = g_setResAddr != 0;','i.available = g_setResAddr != 0 && !g_liveOff.load();'))
 Add-Content ds-src\CMakeLists.txt "`ntarget_sources(DS2Fix PRIVATE src/WinchesterDS.cpp)" -Encoding ascii
 & "$PSScriptRoot\compile.cmd"
 if($LASTEXITCODE){throw "DS2 integration build failed $LASTEXITCODE"}
}finally{Pop-Location}
