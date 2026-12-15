# SPDX-License-Identifier: GPL-3.0-only
param([Parameter(Mandatory)][string]$Zig, [string]$OutputRoot)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath "$PSScriptRoot\..\..\..").Path
$ui = Join-Path $root 'UI\Source'
$cache = if ($OutputRoot) { Join-Path $OutputRoot 'global' } else { Join-Path $root 'Native\runtime\build-runs\zig-global-cache' }
if (!$OutputRoot) { $OutputRoot = Join-Path $root 'build' }
$folder = Join-Path $OutputRoot ('ui-live-peer-' + [guid]::NewGuid().ToString('N'))
$null = [IO.Directory]::CreateDirectory($folder)
$server = Join-Path $folder 'live-test.exe'
$reader = Join-Path $folder 'reader-test.exe'
$client = Join-Path $folder 'LiveChecks.exe'

# Build both synthetic endpoints here. Never accept a process, host or game path.
$old = $env:ZIG_GLOBAL_CACHE_DIR, $env:ZIG_LOCAL_CACHE_DIR
try {
    $env:ZIG_GLOBAL_CACHE_DIR = $cache
    $env:ZIG_LOCAL_CACHE_DIR = Join-Path $folder 'cache'
    & $Zig c++ -std=c++20 -fms-extensions -O1 "$root\Native\live\reader\reader-test.cpp" -o $reader -luser32
    if ($LASTEXITCODE -ne 0) { throw 'Reader peer build failed.' }
    & $Zig c++ -std=c++20 -fms-extensions -O1 "$root\Native\live\makeup\live-test.cpp" -o $server -lbcrypt -luser32
    if ($LASTEXITCODE -ne 0) { throw 'Live peer build failed.' }
} finally {
    $env:ZIG_GLOBAL_CACHE_DIR, $env:ZIG_LOCAL_CACHE_DIR = $old
}
$source = @(Get-ChildItem -LiteralPath $ui -Filter '*.cs' -File | ForEach-Object FullName)
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /warnaserror+ /optimize+ /unsafe /target:exe /platform:x64 /codepage:65001 /main:LiveChecks `
    /r:System.Windows.Forms.dll /r:System.Drawing.dll /r:System.Web.Extensions.dll /r:System.Runtime.Serialization.dll /r:System.Xml.Linq.dll `
    "/resource:$ui\LiveMakeupCatalog.tsv,NuanNuan.LiveMakeupCatalog.tsv" "/resource:$ui\NuanNuan.ico,NuanNuan.ico" `
    "/out:$client" "$PSScriptRoot\LiveChecks.cs" @source
if ($LASTEXITCODE -ne 0) { throw 'Live client build failed.' }
& $client
if ($LASTEXITCODE -ne 0) { throw 'Cross-process capture and makeup checks failed.' }
