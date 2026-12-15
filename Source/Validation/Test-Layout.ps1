# SPDX-License-Identifier: GPL-3.0-only
# Optional. The matched file is read as data only, never launched or loaded.
[CmdletBinding()]
param(
    [Parameter(Mandatory)] [string]$Zig,
    [Parameter(Mandatory)] [string]$GameExe,
    [Parameter(Mandatory)] [string[]]$Config,
    [Parameter(Mandatory)] [string]$WorkDir,
    [string]$Source = (Join-Path $PSScriptRoot '../Native/runtime/source')
)
$ErrorActionPreference = 'Stop'
$Zig = (Get-Item -LiteralPath $Zig).FullName
if ((& $Zig version) -ne '0.15.2') { throw 'Expected Zig 0.15.2.' }
$Source = (Get-Item -LiteralPath $Source).FullName
$GameExe = (Get-Item -LiteralPath $GameExe).FullName
$WorkDir = [IO.Path]::GetFullPath($WorkDir)
if (Test-Path -LiteralPath $WorkDir) { throw 'Use a new work directory.' }
if ($WorkDir -match '[^\x00-\x7f]') { throw 'Use an ASCII work directory.' }
$locked = [IO.File]::OpenRead($GameExe)
try {
    if ((Get-FileHash -InputStream $locked).Hash -cne 'E95020B2FA4A721DB3DF59FDECF75621730AC559D8835252F6C3B658D5A08993') {
        throw 'Unsupported title. No test run.'
    }
    $null = [IO.Directory]::CreateDirectory($WorkDir)
    $program = Join-Path $WorkDir 'layout_audit.exe'
    $defines = '-DPRICILLA','-DNICOLE_TEST','-DNICOLE_STANDALONE','-DNPC038','-DSTYLIST','-DNUANNUAN_FACE','-DFACE_CORE','-DSTUDIO_CORE','-DPRICILLA_VALENTINA_BODY'
    $includes = foreach ($d in '.','appearance','layout','minhook/include','minhook/src') {
        '-I'
        Join-Path $Source $d
    }
    $support = foreach ($file in 'appearance/face_core_tick.S','render_retirement.S','appearance/trampoline.c',
                        'minhook/src/buffer.c','minhook/src/hook.c','minhook/src/hde/hde64.c') {
        Join-Path $Source $file
    }
    $oldLocal = $env:ZIG_LOCAL_CACHE_DIR
    $oldGlobal = $env:ZIG_GLOBAL_CACHE_DIR
    try {
        $env:ZIG_LOCAL_CACHE_DIR = Join-Path $WorkDir 'cache'
        $env:ZIG_GLOBAL_CACHE_DIR = Join-Path $WorkDir 'global-cache'
        & $Zig cc -municode -target x86_64-windows-gnu -std=gnu11 -O1 -Wall -Wextra -Werror @defines @includes (Join-Path $PSScriptRoot 'layout_audit.c') @support -luser32 -o $program
        if ($LASTEXITCODE -ne 0) { throw 'Offline checker did not build.' }
        foreach ($file in $Config) {
            & $program $GameExe (Get-Item -LiteralPath $file).FullName
            if ($LASTEXITCODE -ne 0) { throw "Layout check failed ($LASTEXITCODE)." }
        }
    } finally {
        $env:ZIG_LOCAL_CACHE_DIR = $oldLocal
        $env:ZIG_GLOBAL_CACHE_DIR = $oldGlobal
    }
} finally {
    $locked.Dispose()
}
