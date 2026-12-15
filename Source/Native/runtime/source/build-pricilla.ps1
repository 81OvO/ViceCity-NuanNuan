param([Parameter(Mandatory)][string]$Zig, [switch]$Test, [switch]$NuanNuanFace, [switch]$FaceCore, [switch]$StudioCore)
$ErrorActionPreference = 'Stop'
if ($FaceCore -and $NuanNuanFace) { throw 'Choose either -FaceCore or -NuanNuanFace.' }
if ($StudioCore -and ($FaceCore -or $NuanNuanFace)) { throw 'Use -StudioCore without other variants.' }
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
    $common = @((Join-Path $stage 'render_retirement.S'), (Join-Path $stage 'appearance/trampoline.c'), (Join-Path $stage 'minhook/src/buffer.c'), (Join-Path $stage 'minhook/src/hook.c'), (Join-Path $stage 'minhook/src/hde/hde64.c'))
    $support = @((Join-Path $stage 'appearance/appearance_timer.S')) + $common
    $coreSupport = @((Join-Path $stage 'appearance/face_core_tick.S')) + $common
    $defines = @('-DPRICILLA','-DPRICILLA_VALENTINA_BODY','-DNICOLE_TEST','-DNICOLE_STANDALONE')
    $npc038 = '-DNPC038'
    $stylist = '-DSTYLIST'
    $workbench = @($npc038, $stylist, '-DNUANNUAN_FACE')
    $coreDefines = @('-DPRICILLA','-DNICOLE_TEST','-DNICOLE_STANDALONE','-DFACE_CORE') + $workbench
    $studioDefines = $coreDefines + @('-DSTUDIO_CORE','-DPRICILLA_VALENTINA_BODY')
    if ($StudioCore) {
        $live = (Get-Item -LiteralPath "$work\..\live").FullName
        $cpp = @('c++','-target','x86_64-windows-gnu','-std=c++20','-O2','-g0',
                 '-Wall','-Wextra','-Werror','-fms-extensions','-I',"$stage\minhook\include")
    }
    if ($Test -and !$FaceCore -and !$StudioCore) {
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
        $binary = Join-Path $out 'nuannuan_face_test.exe'
        & $Zig cc -target x86_64-windows-gnu -std=gnu11 -O1 -Wall -Wextra -Werror @defines @workbench @includes (Join-Path $stage 'tests/nuannuan_face_test.c') @support -luser32 -o $binary
        if ($LASTEXITCODE -ne 0) { throw 'Could not compile nuannuan_face_test' }
        & $binary
        if ($LASTEXITCODE -ne 0) { throw 'nuannuan_face_test failed' }
    }
    if ($Test -and $StudioCore) {
        foreach ($name in 'story-test','reader\appearance-test','reader\reader-test','makeup\live-test') {
            $binary = Join-Path $out ((Split-Path $name -Leaf)+'.exe')
            & $Zig @cpp "$live\$name.cpp" -luser32 -lbcrypt -o $binary
            if ($LASTEXITCODE) { throw "Could not compile $name" }
            if ($name -eq 'makeup\live-test') { & $binary "$live\..\..\UI\Source\LiveMakeupCatalog.tsv" }
            else { & $binary }
            if ($LASTEXITCODE) { throw "$name failed" }
        }
        foreach ($name in @('studio_guard_test','studio_core_test','pricilla_muscle_test','pricilla_shop_mode_test')) {
            $source = Join-Path $stage "tests/$name.c"
            $binary = Join-Path $out "$name.exe"
            & $Zig cc -target x86_64-windows-gnu -std=gnu11 -O1 -Wall -Wextra -Werror @studioDefines @includes $source @coreSupport -luser32 -o $binary
            if ($LASTEXITCODE -ne 0) { throw "Could not compile $name" }
            & $binary
            if ($LASTEXITCODE -ne 0) { throw "$name failed" }
        }
    } elseif ($Test) {
        $binary = Join-Path $out 'face_core_test.exe'
        & $Zig cc -target x86_64-windows-gnu -std=gnu11 -O1 -Wall -Wextra -Werror @coreDefines @includes (Join-Path $stage 'tests/face_core_test.c') @coreSupport -luser32 -o $binary
        if ($LASTEXITCODE -ne 0) { throw 'Could not compile face_core_test' }
        & $binary
        if ($LASTEXITCODE -ne 0) { throw 'face_core_test failed' }
    } else {
        $runtime = Join-Path $out 'NuanNuanRuntime.dll'
        $variant = if ($NuanNuanFace) { $workbench } else { @($npc038,$stylist) }
        if ($FaceCore -or $StudioCore) {
            $defines = if ($StudioCore) { $studioDefines } else { $coreDefines }
            $variant = @()
            $support = $coreSupport
        }
        if ($StudioCore) {
            $defines += '-DNUANNUAN_LIVE'
            foreach ($name in 'story','reader\reader','makeup\NuanNuanLiveMakeup') {
                $object = Join-Path $out ((Split-Path $name -Leaf)+'.o')
                & $Zig @cpp -DNDEBUG -c "$live\$name.cpp" -o $object
                if ($LASTEXITCODE) { throw "Could not compile $name" }
                $support += $object
            }
            $versionResource = Join-Path $out 'version.res'
            & $Zig rc /fo $versionResource (Join-Path $PSScriptRoot 'version.rc')
            if ($LASTEXITCODE) { throw 'Failed to compile the DLL version resource.' }
            $support += @($versionResource,'-lc++','-lbcrypt')
        }
        & $Zig cc -target x86_64-windows-gnu -shared -O2 -s -Wall -Wextra -Werror -std=gnu11 @defines @variant @includes (Join-Path $stage 'runtime.c') @support -luser32 -o $runtime
        if ($LASTEXITCODE -ne 0) { throw 'Failed to compile NuanNuanRuntime.dll' }
        Write-Output "Built: $runtime"
    }
} finally {
    foreach ($name in $old.Keys) { [Environment]::SetEnvironmentVariable($name, $old[$name], 'Process') }
}
