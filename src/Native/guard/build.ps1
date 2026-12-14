param(
    [Parameter(Mandatory)][string] $Zig,
    [string] $SdkInclude = (Join-Path $PSScriptRoot '..\sdk\include'),
    [switch] $Test
)

$ErrorActionPreference = 'Stop'
$Zig = (Resolve-Path -LiteralPath $Zig).Path
$SdkInclude = (Resolve-Path -LiteralPath $SdkInclude).Path
$minHook = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\runtime\source\minhook')).Path
$out = Join-Path $PSScriptRoot 'out'
$temp = Join-Path $PSScriptRoot '.build-tmp'
$globalCache = Join-Path $PSScriptRoot '.build-global-cache'
$null = New-Item -ItemType Directory -Force -Path $out,$temp,$globalCache

$saved = @{}
foreach ($name in 'ZIG_GLOBAL_CACHE_DIR','ZIG_LOCAL_CACHE_DIR','TMP','TEMP') {
    $saved[$name] = [Environment]::GetEnvironmentVariable($name,'Process')
}
try {
    $env:ZIG_GLOBAL_CACHE_DIR = $globalCache
    $env:ZIG_LOCAL_CACHE_DIR = Join-Path $PSScriptRoot '.build-local-cache'
    $env:TMP = $temp
    $env:TEMP = $temp
    $base = @('-target','x86_64-windows-gnu','-O2','-Wall','-Wextra','-Werror')
    $cpp = @('c++','-std=c++20','-s','-I',$SdkInclude,'-I',(Join-Path $minHook 'include'))
    $objects = foreach ($name in 'src/buffer','src/hook','../appearance/trampoline','src/hde/hde64') {
        $source = (Resolve-Path -LiteralPath (Join-Path $minHook "$name.c")).Path
        $object = Join-Path $temp (([IO.Path]::GetFileName($name)) + '.obj')
        & $Zig cc @base -I (Join-Path $minHook 'src') -I (Join-Path $minHook 'include') -c $source -o $object
        if ($LASTEXITCODE -ne 0) { throw "MinHook compilation failed for $name" }
        $object
    }
    $binary = Join-Path $out 'VodkaMakeupGuard.asi'
    & $Zig @cpp @base -shared (Join-Path $PSScriptRoot 'VodkaMakeupGuard.cpp') @objects -o $binary
    if ($LASTEXITCODE -ne 0) { throw 'VodkaMakeupGuard build failed.' }

    if ($Test) {
        $testExe = Join-Path $out 'guard-test.exe'
        & $Zig @cpp @base (Join-Path $PSScriptRoot 'guard-test.cpp') @objects -o $testExe
        if ($LASTEXITCODE -ne 0) { throw 'VodkaMakeupGuard offline test build failed.' }
        & $testExe
        if ($LASTEXITCODE -ne 0) { throw 'VodkaMakeupGuard offline test failed.' }
    }
    Get-FileHash -LiteralPath $binary -Algorithm SHA256
} finally {
    foreach ($name in $saved.Keys) { [Environment]::SetEnvironmentVariable($name,$saved[$name],'Process') }
}
