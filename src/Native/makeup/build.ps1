param(
    [Parameter(Mandatory)][string] $Zig,
    [string] $SdkInclude = (Join-Path $PSScriptRoot '..\sdk\include'),
    [switch]$Test,
    [string]$CompatibilityRoot = ''
)

$ErrorActionPreference = 'Stop'
$Zig = (Resolve-Path -LiteralPath $Zig).Path
$SdkInclude = (Resolve-Path -LiteralPath $SdkInclude).Path
$out = Join-Path $PSScriptRoot 'out'
$temp = Join-Path $PSScriptRoot '.build-tmp'
$null = New-Item -ItemType Directory -Force -Path $out,$temp
$catalog = Get-Content -LiteralPath (Join-Path $PSScriptRoot 'makeup_catalog.tsv') -Encoding UTF8
$ids = @($catalog | Select-Object -Skip 1 | ForEach-Object {
    if ($_ -notmatch '^([0-9A-F]{8})\tgame\t4BDD4939\t') { throw "Invalid native catalogue row: $_" }
    '0x{0}u' -f $Matches[1]
} | Sort-Object -Unique)
if ($catalog.Count -ne 70 -or $ids.Count -ne 69) { throw 'Expected 69 distinct native makeup items.' }
$header = "#pragma once`r`n#include <array>`r`n#include <cstdint>`r`ninline constexpr std::array<uint32_t, $($ids.Count)> CatalogIds{`r`n    " +
    ($ids -join ",`r`n    ") + "`r`n};`r`n"
[IO.File]::WriteAllText((Join-Path $out 'catalog_ids.hpp'), $header, [Text.Encoding]::ASCII)

$saved = @{}
foreach ($name in 'ZIG_GLOBAL_CACHE_DIR','ZIG_LOCAL_CACHE_DIR','TMP','TEMP','VODKA_TEST_COMPAT_ROOT') {
    $saved[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
}
try {
    $env:ZIG_GLOBAL_CACHE_DIR = Join-Path $PSScriptRoot '.build-global-cache'
    $env:ZIG_LOCAL_CACHE_DIR = Join-Path $PSScriptRoot '.build-local-cache'
    $env:TMP = $temp
    $env:TEMP = $temp
    $compile = @('c++','-target','x86_64-windows-gnu','-std=c++20','-O2','-s','-Wall','-Wextra',
                 '-Werror','-fms-extensions','-I',$SdkInclude,'-I',$out,'-lbcrypt')
    $binary = Join-Path $out 'VodkaLiveMakeup.asi'
    & $Zig @compile -shared (Join-Path $PSScriptRoot 'VodkaLiveMakeup.cpp') -o $binary
    if ($LASTEXITCODE -ne 0) { throw 'VodkaLiveMakeup build failed.' }
    if ($Test) {
        $env:VODKA_TEST_COMPAT_ROOT = if ($CompatibilityRoot) { (Resolve-Path -LiteralPath $CompatibilityRoot).Path } else { '' }
        $testExe = Join-Path $out 'live-test.exe'
        & $Zig @compile (Join-Path $PSScriptRoot 'live-test.cpp') -o $testExe
        if ($LASTEXITCODE -ne 0) { throw 'VodkaLiveMakeup offline test build failed.' }
        & $testExe $binary
        if ($LASTEXITCODE -ne 0) { throw 'VodkaLiveMakeup offline test failed.' }
    }
    Get-FileHash -LiteralPath $binary -Algorithm SHA256
} finally {
    foreach ($name in $saved.Keys) { [Environment]::SetEnvironmentVariable($name, $saved[$name], 'Process') }
}
