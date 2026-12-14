# SPDX-License-Identifier: GPL-3.0-only
[CmdletBinding()]
param([string]$Zig, [switch]$Test)
$ErrorActionPreference = 'Stop'
if (!$Zig) { $Zig = (Get-Command zig.exe -CommandType Application -ErrorAction Stop).Source }
$Zig = (Resolve-Path -LiteralPath $Zig).Path
$version = & $Zig version
if ($LASTEXITCODE -or $version -ne '0.15.2') { throw 'Use Zig 0.15.2 (Windows x64) for this release.' }

$native = Join-Path $PSScriptRoot 'Native'
$ui = Join-Path $PSScriptRoot 'UI'
$studio = Join-Path $PSScriptRoot 'Studio'
$build = Join-Path $PSScriptRoot 'build'
$output = Join-Path $build 'Studio'
$stage = Join-Path $build ('stage-' + [Guid]::NewGuid().ToString('N'))
if (Test-Path -LiteralPath $output) { throw 'Move the previous build\Studio to another folder first.' }

# Keep the same switches as the shipped build. Never select an older DLL left in build-runs.
$result = & "$native\runtime\source\build-pricilla.ps1" -Zig $Zig -VodkaFace
if ($result -isnot [string] -or !$result.StartsWith('Built: ')) { throw 'Runtime build did not report an output file.' }
$dll = $result.Substring(7)
$hash = (Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash
$roles = Get-Content -LiteralPath "$studio\人物版本\roles.json" -Raw -Encoding UTF8 | ConvertFrom-Json
if ($roles.Studio -cne $hash) {
    throw "Runtime differs from the reviewed release ($hash). See README.md for custom builds."
}
Write-Host "MandyLarpRuntime.dll $hash"
if ($Test) { & "$native\runtime\source\build-pricilla.ps1" -Zig $Zig -Test }
foreach ($project in 'reader','guard','makeup') {
    & "$native\$project\build.ps1" -Zig $Zig -Test:$Test
}
& "$ui\build.ps1" -Test:$Test

# This tree has only the workbench components. No host, framework or local settings.
$files = [ordered]@{
    'mods\MandyLarpRuntime.dll' = $dll
    '人物版本\Studio\MandyLarpRuntime.dll' = $dll
    '人物工作台\VodkaStudio.exe' = "$ui\人物工作台\VodkaStudio.exe"
    'shvi\plugins\NpcTargetReader.asi' = "$native\reader\out\NpcTargetReader.asi"
    'shvi\plugins\VodkaMakeupGuard.asi' = "$native\guard\out\VodkaMakeupGuard.asi"
    'shvi\plugins\VodkaLiveMakeup.asi' = "$native\makeup\out\VodkaLiveMakeup.asi"
}
foreach ($file in '人物工作台\Apply.ps1','人物工作台\Palette.ps1','人物工作台\Studio.Common.ps1',
                  '人物版本\Vodka038Palette.ps1','人物版本\VodkaRole.Common.ps1','人物版本\roles.json') {
    $files.Add($file, (Join-Path $studio $file))
}
foreach ($entry in $files.GetEnumerator()) {
    $dest = Join-Path $stage $entry.Key
    $null = [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest))
    [IO.File]::Copy($entry.Value, $dest, $false)
    if ((Get-FileHash -LiteralPath $dest).Hash -cne (Get-FileHash -LiteralPath $entry.Value).Hash) {
        throw "Copy verification failed for $($entry.Key)"
    }
}
[IO.Directory]::Move($stage, $output)
Write-Host "Built $($files.Count) files in $output"
