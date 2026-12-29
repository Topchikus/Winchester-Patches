param([string]$DS2Source,[string]$RE5Source,[string]$Archives,[switch]$PackageOnly)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
if(!$PackageOnly){
    & "$root/modules/ds/live/build.ps1" -Source $DS2Source
    & "$root/modules/re/live/build.ps1" -Source $RE5Source
}
New-Item -ItemType Directory -Force "$root/dist","$root/obj" | Out-Null
if(!$Archives){$Archives="$root/obj"}
$sha=foreach($id in 'ds','re'){
    $pkg=Get-Content "$root/modules/$id/module.json" -Raw -Encoding utf8|ConvertFrom-Json
    $inputZip=Join-Path $Archives "$id.zip"
    if(!(Test-Path -LiteralPath $inputZip)){Invoke-WebRequest $pkg.url -OutFile $inputZip}
    if((Get-FileHash $inputZip).Hash -ne $pkg.digest){throw "$id upstream hash mismatch"}
    if($id -eq 'ds'){
        $title='DS2';$plugin='dinput8.dll';$live="$root/obj/ds-build/dinput8.dll"
        $notices='DS2Fix-MIT.txt','DS2Fix-Third-Party.md','DXVK.txt'
    }else{
        $title='RE5';$plugin='RE5Fix.asi';$live="$root/obj/re5live/RE5Fix.asi"
        $notices='RE5Fix-MIT.txt','RE5Fix-Licenses.txt','mINI.txt','safetyhook.txt','Zycore.txt','Zydis.txt'
    }
    $name=if($id -eq "re"){"Winchester-RE5-0.1.3-r2.zip"}else{"Winchester-DS2-0.1.3.zip"}
    $path=Join-Path "$root/dist" $name
    $old=[IO.Compression.ZipFile]::OpenRead($inputZip)
    $out=[IO.Compression.ZipFile]::Open($path,[IO.Compression.ZipArchiveMode]::Create)
    try{
        foreach($file in $pkg.files){
            $entry=$old.GetEntry($file)
            if(!$entry){throw "$id missing file $file"}
            $key=if($file -eq $plugin){"original/$file"}else{$file}
            $source=$entry.Open()
            $dest=$out.CreateEntry($key).Open()
            try{$source.CopyTo($dest)}finally{$source.Dispose();$dest.Dispose()}
        }
        foreach($n in $notices){[IO.Compression.ZipFileExtensions]::CreateEntryFromFile($out,"$root/licenses/$n","licenses/$n")|Out-Null}
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($out,$live,$plugin)|Out-Null
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($out,"$root/README.md","README.md")|Out-Null
    }finally{$out.Dispose();$old.Dispose()}
    (Get-FileHash $path).Hash+'  '+$name
}
$sha|Set-Content "$root/dist/SHA256SUMS.txt" -Encoding ascii
$sha
