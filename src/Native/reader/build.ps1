param(
    [Parameter(Mandatory)][string] $Zig,
    [string] $SdkInclude = (Join-Path $PSScriptRoot '..\sdk\include'),
    [switch]$Test
)

$ErrorActionPreference = 'Stop'
$Zig = (Resolve-Path -LiteralPath $Zig).Path
$SdkInclude = (Resolve-Path -LiteralPath $SdkInclude).Path
$output = Join-Path $PSScriptRoot 'out'
$temp = Join-Path $PSScriptRoot '.build-tmp'
$null = New-Item -ItemType Directory -Force -Path $output,$temp
$saved = @{}
foreach ($name in 'ZIG_GLOBAL_CACHE_DIR','ZIG_LOCAL_CACHE_DIR','TMP','TEMP') {
    $saved[$name] = [Environment]::GetEnvironmentVariable($name, 'Process')
}
try {
    $env:ZIG_GLOBAL_CACHE_DIR = Join-Path $PSScriptRoot '.build-global-cache'
    $env:ZIG_LOCAL_CACHE_DIR = Join-Path $PSScriptRoot '.build-local-cache'
    $env:TMP = $temp
    $env:TEMP = $temp
    $compile = @('c++','-target','x86_64-windows-gnu','-std=c++20','-O2','-s','-Wall','-Wextra',
                 '-Werror','-fms-extensions','-I',$SdkInclude,'-I',$PSScriptRoot,'-luser32')
    & $Zig @compile -shared (Join-Path $PSScriptRoot 'NpcTargetReader.cpp') -o (Join-Path $output 'NpcTargetReader.asi')
    if ($LASTEXITCODE -ne 0) { throw 'NpcTargetReader build failed.' }
    if ($Test) {
        $testExe = Join-Path $output 'NpcTargetReaderTest.exe'
        & $Zig @compile (Join-Path $PSScriptRoot 'NpcTargetReaderTest.cpp') -o $testExe
        if ($LASTEXITCODE -ne 0) { throw 'NpcTargetReader offline test build failed.' }
        & $testExe
        if ($LASTEXITCODE -ne 0) { throw 'NpcTargetReader offline test failed.' }
    }
} finally {
    foreach ($name in $saved.Keys) { [Environment]::SetEnvironmentVariable($name, $saved[$name], 'Process') }
}

