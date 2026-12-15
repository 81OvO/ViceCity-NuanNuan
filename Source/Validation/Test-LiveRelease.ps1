# SPDX-License-Identifier: GPL-3.0-only
#Requires -Version 7.0
# Run from an extracted package. No game, host, or existing reader data.
param([Parameter(Mandatory)][string]$Zig)
$ErrorActionPreference = 'Stop'
$src = (Get-Item -LiteralPath "$PSScriptRoot\..").FullName
$studio = (Get-Item -LiteralPath "$src\..\Studio\人物工作台\NuanNuanStudio.exe").FullName
$record = @(Get-Content -LiteralPath "$src\Release-Studio.sha256" -Encoding UTF8 |
    Where-Object { $_ -cmatch '^[A-F0-9]{64}  人物工作台/NuanNuanStudio\.exe$' })
if ($record.Count -ne 1 -or (Get-FileHash -LiteralPath $studio).Hash -cne $record[0].Substring(0,64)) {
    throw 'Unexpected workbench release. Start from a verified, extracted package.'
}
$out = Join-Path $src ('build\r-' + [guid]::NewGuid().ToString('N').Substring(0,8))
$null = New-Item -ItemType Directory -Path $out
& "$src\UI\tests\LivePeer\Test-LivePeer.ps1" -Zig $Zig -OutputRoot $out
$peers = @(Get-ChildItem -LiteralPath $out -Directory -Filter 'ui-live-peer-*')
if ($peers.Count -ne 1) { throw 'Expected only the newly built peers.' }
$test = Join-Path $peers[0].FullName 'Acceptance.exe'
& "$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe" /nologo /warnaserror+ /codepage:65001 /optimize+ /target:exe /platform:x64 "/out:$test" "$PSScriptRoot\Acceptance.cs"
if ($LASTEXITCODE) { throw 'Release UI check build failed.' }
& $test $studio
if ($LASTEXITCODE) { throw 'Release UI check failed.' }
