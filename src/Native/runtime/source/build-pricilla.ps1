param([Parameter(Mandatory)][string]$Zig, [switch]$Test, [switch]$VodkaFace)
$ErrorActionPreference = 'Stop'
$Zig = (Resolve-Path -LiteralPath $Zig).Path
$work = Split-Path $PSScriptRoot -Parent
$runs = Join-Path $work 'build-runs'
if ($runs -match '[^\x00-\x7f]' -or $Zig -match '[^\x00-\x7f]') {
    throw 'The build workspace and Zig path must contain only ASCII characters.'
}
$stage = Join-Path $runs ([guid]::NewGuid().ToString('N'))
$out = Join-Path $stage 'build'
$cache = Join-Path $stage 'cache'
$tmp = Join-Path $stage 'tmp'
$null = New-Item -ItemType Directory -Path $stage,$out,$cache,$tmp -Force
# Copy source inputs to an ASCII path; do not copy or execute bundled binaries.
Get-ChildItem -LiteralPath $PSScriptRoot -File | Where-Object { $_.Extension -in '.h','.c','.inc','.S' } | Copy-Item -Destination $stage
foreach ($name in @('appearance','layout','minhook','tests')) {
    $inputDir = Join-Path $PSScriptRoot $name
    Get-ChildItem -LiteralPath $inputDir -File -Recurse |
        Where-Object { $_.Extension -in '.h','.c','.inc','.S' } | ForEach-Object {
            $relative = $_.FullName.Substring($PSScriptRoot.Length + 1)
            $destination = Join-Path $stage $relative
            $null = New-Item -ItemType Directory -Path (Split-Path $destination -Parent) -Force
            Copy-Item -LiteralPath $_.FullName -Destination $destination
        }
}
$old = @{}
foreach ($name in @('ZIG_GLOBAL_CACHE_DIR','ZIG_LOCAL_CACHE_DIR','TEMP','TMP')) { $old[$name] = [Environment]::GetEnvironmentVariable($name, 'Process') }
try {
    $env:ZIG_GLOBAL_CACHE_DIR = Join-Path $runs 'zig-global-cache'
    $env:ZIG_LOCAL_CACHE_DIR = $cache
    $env:TEMP = $tmp
    $env:TMP = $tmp
    $includes = @('-I', (Join-Path $stage 'appearance'), '-I', (Join-Path $stage 'layout'), '-I', (Join-Path $stage 'minhook/include'), '-I', (Join-Path $stage 'minhook/src'))
    $support = @((Join-Path $stage 'appearance/appearance_timer.S'), (Join-Path $stage 'render_retirement.S'), (Join-Path $stage 'appearance/trampoline.c'), (Join-Path $stage 'minhook/src/buffer.c'), (Join-Path $stage 'minhook/src/hook.c'), (Join-Path $stage 'minhook/src/hde/hde64.c'))
    $defines = @('-DPRICILLA','-DPRICILLA_VALENTINA_BODY','-DNICOLE_TEST','-DNICOLE_STANDALONE')
    $npc038 = '-DNPC038'
    $stylist = '-DSTYLIST'
    $workbench = @($npc038, $stylist, '-DVODKA_FACE')
    if ($Test) {
        foreach ($name in @('pricilla_runtime_test','pricilla_display_test','pricilla_donor_test','pricilla_shop_mode_test','pricilla_muscle_test')) {
            $source = Join-Path $stage "tests/$name.c"
            if (!(Test-Path -LiteralPath $source)) { throw "Missing test source: $name.c" }
            $binary = Join-Path $out "$name.exe"
            & $Zig cc -target x86_64-windows-gnu -std=gnu11 -O1 -Wall -Wextra -Werror @defines @includes $source @support -luser32 -o $binary
            if ($LASTEXITCODE -ne 0) { throw "Could not compile $name" }
            & $binary
            if ($LASTEXITCODE -ne 0) { throw "$name failed" }
        }
        $binary = Join-Path $out 'npc038_test.exe'
        & $Zig cc -target x86_64-windows-gnu -std=gnu11 -O1 -Wall -Wextra -Werror @defines $npc038 @includes (Join-Path $stage 'tests/npc038_test.c') @support -luser32 -o $binary
        if ($LASTEXITCODE -ne 0) { throw 'Could not compile npc038_test' }
        & $binary
        if ($LASTEXITCODE -ne 0) { throw 'npc038_test failed' }
        $binary = Join-Path $out 'stylist_test.exe'
        & $Zig cc -target x86_64-windows-gnu -std=gnu11 -O1 -Wall -Wextra -Werror @defines $npc038 $stylist @includes (Join-Path $stage 'tests/stylist_test.c') @support -luser32 -o $binary
        if ($LASTEXITCODE -ne 0) { throw 'Could not compile stylist_test' }
        & $binary
        if ($LASTEXITCODE -ne 0) { throw 'stylist_test failed' }
        $binary = Join-Path $out 'vodka_face_test.exe'
        & $Zig cc -target x86_64-windows-gnu -std=gnu11 -O1 -Wall -Wextra -Werror @defines @workbench @includes (Join-Path $stage 'tests/vodka_face_test.c') @support -luser32 -o $binary
        if ($LASTEXITCODE -ne 0) { throw 'Could not compile vodka_face_test' }
        & $binary
        if ($LASTEXITCODE -ne 0) { throw 'vodka_face_test failed' }
    } else {
        $runtime = Join-Path $out 'MandyLarpRuntime.dll'
        $variant = if ($VodkaFace) { $workbench } else { @($npc038,$stylist) }
        & $Zig cc -target x86_64-windows-gnu -shared -O2 -s -Wall -Wextra -Werror -std=gnu11 @defines @variant @includes (Join-Path $stage 'runtime.c') @support -luser32 -o $runtime
        if ($LASTEXITCODE -ne 0) { throw 'Failed to compile MandyLarpRuntime.dll' }
        Write-Output "Built: $runtime"
    }
} finally {
    foreach ($name in $old.Keys) { [Environment]::SetEnvironmentVariable($name, $old[$name], 'Process') }
}
