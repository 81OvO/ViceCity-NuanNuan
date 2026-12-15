# SPDX-License-Identifier: GPL-3.0-only
# Cross-process test using the compiled workbench and the native guard's own channel.
param([Parameter(Mandatory)][string]$Zig,[string]$Studio)
$ErrorActionPreference='Stop'
if(!$Studio){$Studio=Join-Path $PSScriptRoot '..\build\Studio'}
$Studio=(Get-Item -LiteralPath $Studio).FullName
if($PSEdition -eq 'Core'){
    & "$env:SystemRoot\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File $PSCommandPath -Zig $Zig -Studio $Studio
    if($LASTEXITCODE){throw 'Guard IPC test failed'}
    return
}
$src=(Get-Item -LiteralPath "$PSScriptRoot\..\Native\runtime\source").FullName
$out=Join-Path $PSScriptRoot ('..\build\guard-'+[guid]::NewGuid().ToString('N'))
$null=[IO.Directory]::CreateDirectory($out)
$includes=foreach($d in '.','appearance','layout','minhook/include','minhook/src'){'-I'; Join-Path $src $d}
$support=foreach($f in 'appearance/face_core_tick.S','render_retirement.S','appearance/trampoline.c',
                      'minhook/src/buffer.c','minhook/src/hook.c','minhook/src/hde/hde64.c'){Join-Path $src $f}
$defines='-DPRICILLA','-DNICOLE_TEST','-DNICOLE_STANDALONE','-DNPC038','-DSTYLIST','-DNUANNUAN_FACE',
         '-DFACE_CORE','-DSTUDIO_CORE','-DPRICILLA_VALENTINA_BODY'
$env:ZIG_LOCAL_CACHE_DIR="$out\cache"
$env:ZIG_GLOBAL_CACHE_DIR="$src\..\build-runs\zig-global-cache"
$exe="$out\guard_channel_fixture.exe"
& $Zig cc -target x86_64-windows-gnu -std=gnu11 -O1 -Wall -Wextra -Werror @defines @includes "$PSScriptRoot\guard_channel_fixture.c" @support -luser32 -o $exe
if($LASTEXITCODE){throw 'Could not compile fixture'}
$ui=Get-ChildItem -LiteralPath $Studio -Recurse -File -Filter NuanNuanStudio.exe
if(@($ui).Count -ne 1){throw 'Expected a single workbench EXE'}
$asm=[Reflection.Assembly]::Load([IO.File]::ReadAllBytes($ui.FullName))
$type=$asm.GetType('MakeupGuardConnection',$true)
$flags=[Reflection.BindingFlags]'Instance,NonPublic'
$read=$type.GetMethod('ReadStatus',$flags)
$write=$type.GetMethod('SetRequested',$flags)
$active=$asm.GetType('MakeupGuardStatus').GetField('Active',$flags)
$count=$asm.GetType('MakeupGuardStatus').GetField('BlockedCount',$flags)
$info=New-Object Diagnostics.ProcessStartInfo
$info.FileName=$exe
$info.WorkingDirectory=$out
$info.UseShellExecute=$false
$info.RedirectStandardInput=$true
$info.RedirectStandardOutput=$true
$info.CreateNoWindow=$true
$proc=[Diagnostics.Process]::Start($info)
$client=$null
function Read-Reply {
    $line=$proc.StandardOutput.ReadLineAsync()
    if(!$line.Wait(5000) -or $null -eq $line.Result){throw 'Channel fixture stopped responding'}
    return $line.Result
}
function Confirm-Word([string]$op,[int]$value){
    $proc.StandardInput.WriteLine($op)
    if([int](Read-Reply) -ne $value){throw "Unexpected control word for $op"}
}
try{
    $idText,$timeText=(Read-Reply).Split(' ')
    if([int]$idText -ne $proc.Id){throw 'Wrong process'}
    $name=$type.GetMethod('MapName',[Reflection.BindingFlags]'Static,NonPublic').Invoke($null,@([int]$idText,[uint64]$timeText))
    $mmf=[IO.MemoryMappedFiles.MemoryMappedFile]::OpenExisting($name)
    $client=$type.GetConstructors($flags)[0].Invoke(@([int]$idText,[uint64]$timeText,$mmf,$null,$null))
    if(!$active.GetValue($read.Invoke($client,$null))){throw 'Not active'}
    $null=$write.Invoke($client,@($false))
    Confirm-Word '?' 2
    Confirm-Word 'p' 0
    Confirm-Word 'r' 2
    $stale=$false
    try{$null=$write.Invoke($client,@($true))}catch{$stale=$_.Exception.GetBaseException() -is [IO.IOException]}
    if(!$stale -or $active.GetValue($read.Invoke($client,$null))){throw 'Stale generation accepted'}
    $null=$write.Invoke($client,@($true))
    Confirm-Word 'c' 3
    if($count.GetValue($read.Invoke($client,$null)) -ne 1){throw 'Counter mismatch'}
    'PASS native guard and compiled UI: shared name, identity, toggle, pause, resume, stale click, count'
}finally{
    if($client){$client.Dispose()}
    if(!$proc.HasExited){$proc.StandardInput.Close(); if(!$proc.WaitForExit(5000)){$proc.Kill()}}
    $proc.Dispose()
}
