# SPDX-License-Identifier: GPL-3.0-only
#Requires -Version 7.0
param([Parameter(Mandatory)][string]$Root,[Parameter(Mandatory)][string]$BaseBundle,
      [Parameter(Mandatory)][string]$BuiltStudio)
$ErrorActionPreference='Stop'
. "$PSScriptRoot/BundleInputs.ps1"
$repo=Split-Path $PSScriptRoot
$tag=(Get-Content "$repo/release/version.txt" -Raw).Trim()
if($tag -cnotmatch '^v[0-9]+\.[0-9]+\.[0-9]+-preview\.[0-9]+$'){throw 'Bad preview tag'}
$file="NuanNuan-$tag.zip"
$p="$repo/release/$file"
if((Test-Path $p) -or (Test-Path "$p.sha256")){throw 'Version already packaged'}
# Only replace the one pinned digest in the guide. Leave other trust anchors untouched.
$guidePath="$repo/AI-DEPLOY.md"
$guide=Get-Content $guidePath -Raw -Encoding utf8
$pin=[regex]'(?m)^\$expected = ''([0-9A-F]{64})''\r?$'
if($pin.Matches($guide).Count -ne 1 -or !$guide.Contains("$"+"version = '$tag'") -or !$guide.Contains("releases/tag/$tag)")){
 throw 'Update AI-DEPLOY.md version and check its digest line before packaging.'
}
$inputs=Get-BundleInputs
$check=@(& "$PSScriptRoot/Compare-Local.ps1" -Root $Root)
if($check.Count -ne 12 -or ($check | Where-Object Status -ne Match)){throw 'Unreviewed local changes'}
& "$repo/src/Compare-Studio.ps1" -ReleaseStudio $Root -BuiltStudio $BuiltStudio
$dir=Join-Path ([IO.Path]::GetTempPath()) ('NuanNuan-'+[guid]::NewGuid().ToString('N'))
[void][IO.Directory]::CreateDirectory($dir)
$base=[IO.Compression.ZipFile]::OpenRead((Resolve-Path -LiteralPath $BaseBundle).Path)
try {
 foreach($n in $inputs.Keys){
    $dest=Join-Path $dir $n
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
    if($n -match '^(Framework|Source/ScriptHookVI)/'){
        [IO.Compression.ZipFileExtensions]::ExtractToFile($base.GetEntry($n),$dest)
    }else{
        $path=switch -Regex ($n){
            '^Source/Manager/(.+)$' {"$repo/installer/$($Matches[1])";break}
            '^Source/(.+)$' {"$repo/src/$($Matches[1])";break}
            '^Studio/(.+)$' {"$Root/$($Matches[1])";break}
            default {"$repo/$n"}
        }
        Copy-Item -LiteralPath $path -Destination $dest
    }
    if((Get-FileHash -LiteralPath $dest).Hash -cne $inputs[$n]){throw "Staging drift $n"}
 }
} finally {$base.Dispose()}
& "$dir/Source/Manager/build.ps1"
Move-Item -LiteralPath "$dir/Source/Manager/NuanNuan.exe" -Destination "$dir/NuanNuan.exe"
$inputs.Add('NuanNuan.exe',(Get-FileHash "$dir/NuanNuan.exe").Hash)
$inputs.Keys|Sort-Object|ForEach-Object {"$($inputs[$_])  $_"}|Set-Content "$dir/SHA256SUMS.txt" -Encoding utf8
$zip=[IO.Compression.ZipFile]::Open($p,'Create',[Text.Encoding]::UTF8)
try{foreach($n in @($inputs.Keys)+@('SHA256SUMS.txt') | Sort-Object){
 [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dir/$n",$n,'Optimal')
}}finally{$zip.Dispose()}
"$((Get-FileHash $p).Hash)  $file" | Set-Content "$p.sha256" -Encoding ascii
$digest=$pin.Match($guide).Groups[1]
$guide=$guide.Remove($digest.Index,$digest.Length).Insert($digest.Index,(Get-FileHash $p).Hash)
[IO.File]::WriteAllText($guidePath,$guide,[Text.UTF8Encoding]::new($false))
& "$repo/verify.ps1"
Get-Content "$p.sha256"
Write-Host "Staging directory retained for inspection: $dir"
