param([Parameter(Mandatory=$true)][string]$EnhancedSource)
$ErrorActionPreference='Stop'
$root=$PSScriptRoot
$assets=Join-Path $root assets
$build=Join-Path $root obj/native
New-Item -ItemType Directory -Force $assets,$build,"$root/dist"|Out-Null
$art=@{
 'Desk.png'='25D059F88625765C566EF929D55C3A222F9F49FB824A811124B275CD423E9EF9'
 'Pause.png'='6AE556295C4AC7E6B4AD2E1BBE44B13E47FD39B39AD612B60DC8B24F11BBB089'
}
foreach($image in $art.Keys){
 $file=Join-Path $EnhancedSource "assets/$image"
 if((Get-FileHash $file).Hash -ne $art[$image]){throw "Expected Life is Strange Enhanced v7.1.1 art: $image"}
 Copy-Item -LiteralPath $file -Destination $assets -Force
}
Push-Location $build
try{
 & "$root/native/build.cmd"
 if($LASTEXITCODE){throw 'Renderer build failed'}
}finally{Pop-Location}
$name='Winchester-LiS-0.1.3.zip'
$archivePath=Join-Path "$root/dist" $name
$zip=[IO.Compression.ZipFile]::Open($archivePath,[IO.Compression.ZipArchiveMode]::Create)
try{
 [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$build/d3d9.dll","Binaries/Win32/d3d9.dll")|Out-Null
 [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$root/modules/lis/README.md","README.md")|Out-Null
}finally{$zip.Dispose()}
(Get-FileHash $archivePath).Hash+"  $name"|Set-Content "$archivePath.sha256" -Encoding ASCII